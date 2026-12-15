#include <unistd.h>
#include <string.h>
#include <iostream>
#include <vector>
#include <sstream>
#include <sys/wait.h>
#include <iomanip>
#include <limits.h>
#include "Commands.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#define READ_MAX_LENGTH 4096

//#include "../../../../../../../../Program Files/JetBrains/CLion 2024.1.1/bin/mingw/x86_64-w64-mingw32/include/limits.h"

using namespace std;

const std::string WHITESPACE = " \n\r\t\f\v";
extern char **__environ;

#if 0
#define FUNC_ENTRY()  \
  cout << __PRETTY_FUNCTION__ << " --> " << endl;

#define FUNC_EXIT()  \
  cout << __PRETTY_FUNCTION__ << " <-- " << endl;
#else
#define FUNC_ENTRY()
#define FUNC_EXIT()
#endif

string _ltrim(const std::string &s) {
    size_t start = s.find_first_not_of(WHITESPACE);
    return (start == std::string::npos) ? "" : s.substr(start);
}

string _rtrim(const std::string &s) {
    size_t end = s.find_last_not_of(WHITESPACE);
    return (end == std::string::npos) ? "" : s.substr(0, end + 1);
}

string _trim(const std::string &s) {
    return _rtrim(_ltrim(s));
}

int _parseCommandLine(const char *cmd_line, char **args) {
    FUNC_ENTRY()
    int i = 0;
    std::istringstream iss(_trim(string(cmd_line)).c_str());
    for (std::string s; iss >> s;) {
        args[i] = (char *) malloc(s.length() + 1);
        memset(args[i], 0, s.length() + 1);
        strcpy(args[i], s.c_str());
        args[++i] = NULL;
    }
    return i;
    FUNC_EXIT()
}

bool _isBackgroundComamnd(const char *cmd_line) {
    const string str(cmd_line);
    return str[str.find_last_not_of(WHITESPACE)] == '&';
}

void _removeBackgroundSign(char *cmd_line) {
    const string str(cmd_line);
    // find last character other than spaces
    unsigned int idx = str.find_last_not_of(WHITESPACE);
    // if all characters are spaces then return
    if (idx == string::npos) {
        return;
    }
    // if the command line does not end with & then return
    if (cmd_line[idx] != '&') {
        return;
    }
    // replace the & (background sign) with space and then remove all tailing spaces.
    cmd_line[idx] = ' ';
    // truncate the command line string up to the last non-space character
    cmd_line[str.find_last_not_of(WHITESPACE, idx) + 1] = 0;
}

static bool envVarExists(const std::string& var_name) {
    int fd = open("/proc/self/environ", O_RDONLY);
    if (fd == -1) {
        perror("smash error: open failed");
        return false;
    }
    std::string content;
    char buf[BUFSIZ];
    ssize_t bytes_read;
    while ((bytes_read = read(fd, buf, sizeof(buf))) > 0) {
        content.append(buf, bytes_read);
    }
    if (bytes_read == -1) {
        perror("smash error: read failed");
        close(fd);
        return false;
    }
    close(fd);
    std::string prefix = var_name + "=";
    size_t pos = 0;
    while (pos < content.size()) {
        size_t null_pos = content.find('\0', pos);
        if (null_pos == std::string::npos) {
            null_pos = content.size();
        }
        std::string entry = content.substr(pos, null_pos - pos);
        if (entry.compare(0, prefix.size(), prefix) == 0) {
            return true;
        }
        pos = null_pos + 1;
    }
    return false;
}
static void removeFromEnviron(const std::string& var_name) {
    if (__environ == nullptr) {
        return;
    }
    std::string prefix = var_name + "=";
    for (int i = 0; __environ[i] != nullptr; ++i) {
        if (strncmp(__environ[i], prefix.c_str(), prefix.size()) == 0) {
            for (int j = i; __environ[j] != nullptr; j++) {
                __environ[j] = __environ[j + 1];
            }
            return;
        }
    }
}

Command::Command(const char *cmd_line) {
    this->cmd_line = cmd_line;
    char cmd_c[COMMAND_MAX_LENGTH+1];
    strcpy(cmd_c,cmd_line);
    _removeBackgroundSign(cmd_c);
    num_args = _parseCommandLine(cmd_c,args);
}

Command::~Command() {
    for (int i = 0; i < num_args; i++) {
        free(args[i]);
    }
}

void ExternalCommand::execute() {
    pid_t pid = fork();
    if (pid == -1) {
        perror("smash error: fork failed");
        return;
    }
    if (pid == 0) {
        //if son
        setpgrp();
        if (cmd_line.find('*') != string::npos || cmd_line.find('?') != string::npos) {
            char clean[COMMAND_MAX_LENGTH+1];
            strcpy(clean,cmd_line.c_str());
            _removeBackgroundSign(clean);
            char* bash_args[] ={(char*)"/bin/bash", (char*)"-c", clean, NULL};
            execv("/bin/bash", bash_args);     //go to bash and send bash_args
            perror("smash error: execv failed");
            exit(1);
        }
        else {
            execvp(args[0],args);
            perror("smash error: execvp failed");
            exit(1);
        }
    }
    if(timeout_dur > 0) {
        SmallShell::getInstance().addTimeout(pid, timeout_dur, getCmdOriginal());
    }
    if (!_isBackgroundComamnd(cmd_line.c_str())){  //if doesn't end with "&"
                                                            //bc we don't want ctrl c to stop background commands
        SmallShell::getInstance().setCurrFgPid(pid, getCmdOriginal());       //the only copy of smash gets son's pid
        waitpid(pid, NULL, 0);                           //wait till son finish (or dies... :/ )
        SmallShell::getInstance().setCurrFgPid(-1);      //no one in front now
    }
    else {
        SmallShell::getInstance().getJobs().addJob(this, pid);
    }

}
void RedirectionCommand::execute() {
    char clean[COMMAND_MAX_LENGTH+1];
    strcpy(clean,cmd_line.c_str());
    _removeBackgroundSign(clean);
    string line = clean;
    size_t position = line.find('>');
    bool flag = false;
    if (position != string::npos) {
        if (line[position+1] == '>') {
            flag = true;
        }
    }
    int i = 0;
    if (flag) {
        i++;
    }
    string cmd_string = _trim(line.substr(0,position));
    string file_name = _trim(line.substr(position+i+1));

    int old_stdout = dup(1);
    if (old_stdout == -1) {
        perror("smash error: dup failed");
        return;
    }
    int flags = O_WRONLY | O_CREAT;
    if (flag) {
        flags |= O_APPEND;
    }
    else {
        flags |= O_TRUNC;
    }
    int fd = open(file_name.c_str(),flags,0666);
    if (fd == -1) {
        perror("smash error: open failed");
        close(old_stdout);
        return;
    }
    if (dup2(fd,1) == -1) {
        perror("smash error: dup2 failed");
        close(fd);
        close(old_stdout);
        return;
    }
    close(fd);

    Command* cmd = SmallShell::getInstance().CreateCommand(cmd_string.c_str());
    if (cmd != nullptr) {
        cmd->execute();
        delete cmd;
    }
    cout.flush();           //empty any leftovers before going back to old cout
    if (dup2(old_stdout,1) == -1) {
        perror("smash error: dup2 failed");
        close(old_stdout);
        return;
    }
    close(old_stdout);

}

void PipeCommand::execute() {
    char clean[COMMAND_MAX_LENGTH+1];
    strcpy(clean,cmd_line.c_str());
    _removeBackgroundSign(clean);
    string line = clean;
    size_t position = line.find('|');
    bool flag = false;
    if (position != string::npos) {
        if (line[position+1] == '&') {
            flag = true;
        }
    }
    int i = 0;
    if (flag) {
        i++;
    }
    string first_cmd_string = _trim(line.substr(0,position));
    string second_cmd_string = _trim(line.substr(position+i+1));

    int fd[2];
    if (pipe(fd) == -1) {
        perror("smash error: pipe failed");
        return;
    }
    pid_t pid = fork();
    if (pid == -1) {
        perror("smash error: fork failed");
        close(fd[0]);
        close(fd[1]);
        return;
    }
    if (pid == 0) {
        setpgrp();
        if(dup2(fd[1],1+i) == -1) {
            perror("smash error: dup2 failed");
            close(fd[0]);
            close(fd[1]);
            exit (1);
        }
        close(fd[0]);
        close(fd[1]);
        Command* first_cmd = SmallShell::getInstance().CreateCommand(first_cmd_string.c_str());
        if (first_cmd != nullptr) {
            first_cmd->execute();
        }
        delete first_cmd;
        exit(0);
    }
    pid_t pid2 = fork();
    if (pid2 == -1) {
        perror("smash error: fork failed");
        close(fd[1]);
        close(fd[0]);
        waitpid(pid, NULL, 0);
        return;
    }
    if (pid2 == 0) {
        setpgrp();
        if(dup2(fd[0],0) == -1) {
            perror("smash error: dup2 failed");
            close(fd[1]);
            close(fd[0]);
            exit (1);
        }
        close(fd[1]);
        close(fd[0]);

        Command* second_cmd = SmallShell::getInstance().CreateCommand(second_cmd_string.c_str());
        if (second_cmd != nullptr) {
            second_cmd->execute();
        }
        delete second_cmd;
        exit(0);
    }
    close(fd[0]);
    close(fd[1]);
    waitpid(pid,NULL,0);
    waitpid(pid2,NULL,0);
}


void WhoAmICommand::execute() {
    uid_t uid = getuid();
    int fd = open("/etc/passwd",O_RDONLY);
    if (fd == -1) {
        perror("smash error: open failed");
        return;
    }
    string file_content;
    char buffer[READ_MAX_LENGTH];
    ssize_t bytes_read;
    while ((bytes_read = read(fd, buffer, READ_MAX_LENGTH)) > 0) {
        file_content.append(buffer, bytes_read);
    }
    if (bytes_read == -1) {
        perror("smash error: read failed");
        close(fd);
        return;
    }
    close(fd);

    istringstream iss(file_content);
    string line;
    while (getline(iss,line)) {
        istringstream linestream(line);
        vector<string> subs;
        string sub;
        while (getline(linestream,sub, ':')) {
            subs.push_back(sub);
        }
        if (subs.size() >= 6 && subs[2] == to_string(uid)) {     //6 is the last sub-line we want
            cout << subs[0] << endl;
            cout << subs[2] << endl;
            cout << subs[3] << endl;
            cout << subs[5] << endl;
            return;
        }
        
    }

}

void TimeoutCommand::execute() {
    if (num_args < 3) {
        std::cerr << "smash error: timeout: invalid arguments" << std::endl;
        return;
    }
    int dur = 0;
    try {
        size_t pos = 0;
        std::string durStr(args[1]);
        dur = std::stoi(durStr, &pos);
        if (pos != durStr.length() || dur <= 0) {
            std::cerr << "smash error: timeout: invalid arguments" << std::endl;
            return;
        }
    } catch (...) {
        std::cerr << "smash error: timeout: invalid arguments" << std::endl;
        return;
    }

    std::string trimmed = _trim(cmd_line);//extruct second word
    size_t first_space = trimmed.find_first_of(WHITESPACE);
    size_t dur_start = trimmed.find_first_not_of(WHITESPACE, first_space);
    size_t second_space = trimmed.find_first_of(WHITESPACE, dur_start);
    std::string inner_cmd_str = _trim(trimmed.substr(second_space));
    if (inner_cmd_str.empty()) {
        std::cerr << "smash error: timeout: invalid arguments" << std::endl;
        return;
    }

    SmallShell& smash = SmallShell::getInstance();
    Command* inner_cmd = smash.CreateCommand(inner_cmd_str.c_str());
    if (inner_cmd == nullptr) {
        return;
    }
    inner_cmd->setCmdOriginal(getCmdOriginal());
    ExternalCommand* ext_command = dynamic_cast<ExternalCommand*>(inner_cmd);
    if (ext_command != nullptr) {
        ext_command->setTimeout(dur);
        ext_command->execute();
        delete inner_cmd;
        return;
    }
    inner_cmd->execute();
    delete inner_cmd;
}

struct linux_dirent64 {         //from VM manual
    ino64_t        d_ino;    /* 64-bit inode number */
    off64_t        d_off;    /* 64-bit offset to next structure */
    unsigned short d_reclen; /* Size of this dirent */
    unsigned char  d_type;   /* File type */
    char           d_name[]; /* Filename (null-terminated) */
};

static long long countBlocksUsage(const string &path) {
    struct stat info;
    if (lstat(path.c_str(), &info) == -1) {
        perror("smash error: lstat failed");
        return 0;
    }
    long long blocks_amount = info.st_blocks;
    if (! S_ISDIR(info.st_mode)) {
        return blocks_amount;
    }
    int fd = open(path.c_str(), O_RDONLY | O_DIRECTORY);
    if (fd == -1) {
        perror("smash error: open failed");
        return blocks_amount;
    }
    char buffer[READ_MAX_LENGTH];
    long long bytes_read;
    while ((bytes_read = syscall(SYS_getdents64, fd, buffer, READ_MAX_LENGTH)) > 0 ) {      //first update read_bytes
        long long position = 0;
        while (position < bytes_read) {
            struct linux_dirent64* entry_ptr = (struct linux_dirent64*)(buffer + position);
            string entry_name = entry_ptr->d_name;
            if (entry_name != "." && entry_name != "..") {
                blocks_amount += countBlocksUsage(path + "/"+ entry_name);
            }
            position += entry_ptr->d_reclen;
        }
    }
    if (bytes_read == -1) {
        perror("smash error: getdents64 failed");
    }
    close(fd);
    return blocks_amount;

}

void DiskUsageCommand::execute() {
    if(num_args > 2) {
        cerr<<"smash error: du: too many arguments"<<std::endl;
        return;
    }
    string path = ".";      //current cd
    if (num_args != 1) {
        path = args[1];
    }
    long long blocks_amount = countBlocksUsage(path);
    long long kb_amount = (blocks_amount * 512 +1023 )/1024;
    cout << "Total disk usage: " << kb_amount << " KB" << endl;
}


void ChangeDirCommand::execute() {
    if(num_args > 2) {
        cerr<<"smash error: cd: too many arguments"<<std::endl;
        return;
    }
    if (num_args == 1) {
        return;
    }
    SmallShell& smash = SmallShell::getInstance();
    std::string target = args[1];
    if(target == "-"){
        if(smash.getLastCd().empty()) {
            cerr<<"smash error: cd: OLDPWD not set"<<std::endl;
            return;
        }
        target = smash.getLastCd();
    }
    char cwd[PATH_MAX];
    if(getcwd(cwd, sizeof(cwd)) == nullptr) {
        perror("smash error: getcwd failed");
        return;
    }
    if(chdir(target.c_str()) == -1) {
        perror("smash error: chdir failed");
        return;
    }
    smash.setLastCd(cwd);
}

void GetCurrDirCommand::execute() {
    char cwd[PATH_MAX];
    if(getcwd(cwd, sizeof(cwd))!=nullptr) {
        std::cout<<cwd<<std::endl;
    }
    else {
        perror("smash error: getcwd failed");
    }
}

void ChpromptCommand::execute() {
    if(num_args == 1) {
        SmallShell::getInstance().setPrompt("smash");
    }
    else {
        SmallShell::getInstance().setPrompt(args[1]);
    }
}

void QuitCommand::execute() {
    if (num_args >= 2 && std::string(args[1]) == "kill") {
        SmallShell::getInstance().getJobs().killAllJobs();
    }
    delete this;//next line exit program, need to free the memory
    exit(0);//quit smash with 0 code
}

void JobsList::addJob(Command *cmd, pid_t pid, bool isStopped) {
    removeFinishedJobs();
    int id = 1;
    if (! jobs.empty()) {
        id = jobs.back().jobID+1;
    }
    jobs.emplace_back(id, pid, cmd->getCmdOriginal(), isStopped);
}

void JobsList::printJobsList() {
    removeFinishedJobs();
    jobs.sort([](const JobEntry& a, const JobEntry& b) {
        return a.jobID < b.jobID;
    });
    for (const auto& job : jobs) {
        std::cout << "[" << job.jobID << "] " << job.cmd_line << std::endl;
    }
}

void JobsList::killAllJobs() {
    removeFinishedJobs();
    jobs.sort([](const JobEntry& a, const JobEntry& b) {
        return a.jobID < b.jobID;
    });
    std::cout << "smash: sending SIGKILL signal to " << jobs.size() << " jobs:" << std::endl;
    for (const auto& job : jobs) {
        std::cout << job.pid << ": " << job.cmd_line << std::endl;
        if (kill(job.pid, SIGKILL) == -1) {
            perror("smash error: kill failed");
        }
    }
    jobs.clear();
}

void JobsList::removeFinishedJobs() {
    if (jobs.empty()) {
        return;
    }
    auto it = jobs.begin();
    while (it != jobs.end()) {
        pid_t pid = waitpid(it->pid, NULL, WNOHANG);
        if (pid == it->pid) {
            it = jobs.erase(it);
        }
        else {
            it++;
        }
    }
}

JobsList::JobEntry * JobsList::getJobById(int jobId) {
    for (auto& job : jobs) {
        if (job.jobID == jobId) {
            return &job;
        }
    }
    return nullptr;
}

void JobsList::removeJobById(int jobId) {
    for (auto it = jobs.begin(); it != jobs.end(); it++) {
        if (it->jobID == jobId) {
            jobs.erase(it);
            break;
        }
    }
}

JobsList::JobEntry * JobsList::getLastJob(int *lastJobId) {
    if(jobs.empty()) {
        return nullptr;
    }
    if(lastJobId != nullptr) {
        *lastJobId = jobs.back().jobID;
    }
    return &jobs.back();
}

void JobsList::removeJobByPid(pid_t pid) {
    for (auto it = jobs.begin(); it != jobs.end(); it++) {
        if (it->pid == pid) {
            jobs.erase(it);
            break;
        }
    }
}


void JobsCommand::execute() {
    SmallShell::getInstance().getJobs().printJobsList();
}

void KillCommand::execute() {
    SmallShell& smash = SmallShell::getInstance();
    JobsList& jobs = smash.getJobs();
    jobs.removeFinishedJobs();
    if (num_args != 3) {
        std::cerr << "smash error: kill: invalid arguments" << std::endl;
        return;
    }
    std::string sig(args[1]);
    std::string jobId(args[2]);
    if(sig.size() < 2 || sig[0] != '-') {
        std::cerr << "smash error: kill: invalid arguments" << std::endl;
        return;
    }
    int sigNum = 0;
    int jobNum = 0;
    try {
        size_t tmp = 0;
        std::string sigNumStr = sig.substr(1);
        sigNum = std::stoi(sigNumStr, &tmp);
        if (tmp != sigNumStr.length() || sigNum <= 0) {
            std::cerr << "smash error: kill: invalid arguments" << std::endl;
            return;
        }
        tmp = 0;
        jobNum = std::stoi(jobId, &tmp);
        if (tmp != jobId.length()) {
            std::cerr << "smash error: kill: invalid arguments" << std::endl;
            return;
        }
    }
    catch (...) {
        std::cerr << "smash error: kill: invalid arguments" << std::endl;
        return;
    }
    JobsList::JobEntry* job = jobs.getJobById(jobNum);
    if (job == nullptr) {
        std::cerr << "smash error: kill: job-id " << jobNum << " does not exist" << std::endl;
        return;
    }
    if (kill(job->pid, sigNum) == -1) {
        perror("smash error: kill failed");
        return;
    }
    std::cout << "signal number " << sigNum << " was sent to pid " << job->pid << std::endl;
}

void ForegroundCommand::execute() {
    SmallShell& smash = SmallShell::getInstance();
    JobsList& jobs = smash.getJobs();
    jobs.removeFinishedJobs();
    JobsList::JobEntry* job = nullptr;
    int jobID = 0, status;
    if (num_args == 1) {
        job = jobs.getLastJob(&jobID);
        if (job == nullptr) {
            std::cerr << "smash error: fg: jobs list is empty" << std::endl;
            return;
        }
    }
    else if(num_args == 2) {
        try {
            size_t jobNum = 0;
            std::string numStr(args[1]);
            jobID = std::stoi(numStr, &jobNum);
            if (jobNum != numStr.length()) {
                std::cerr << "smash error: fg: invalid arguments" << std::endl;
                return;
            }
        } catch (...) {
            std::cerr << "smash error: fg: invalid arguments" << std::endl;
            return;
        }
        job = jobs.getJobById(jobID);
        if (job == nullptr) {
            std::cerr << "smash error: fg: job-id " << jobID << " does not exist" << std::endl;
            return;
        }
    }
    else{
        std::cerr << "smash error: fg: invalid arguments" << std::endl;
        return;
    }
    pid_t pid = job->pid;
    std::string job_cmd = job->cmd_line;
    jobID = job->jobID;
    std::cout << job_cmd << " " << pid << std::endl;
    jobs.removeJobById(jobID);
    smash.setCurrFgPid(pid, job_cmd);
    if (waitpid(pid, &status, WUNTRACED) == -1) {
        perror("smash error: waitpid failed");
    }
    smash.setCurrFgPid(-1);
}

void AliasCommand::execute() {
    SmallShell& smash = SmallShell::getInstance();
    std::string clean = _trim(cmd_line);
    char cleanWay[COMMAND_MAX_LENGTH+1];//to remove backgroung sign from alias
    strcpy(cleanWay, clean.c_str());
    _removeBackgroundSign(cleanWay);
    clean = _trim(cleanWay);
    if (clean == "alias") {
        smash.printAliases();
        return;
    }
    if (clean.size() <= 5 || clean.substr(0, 5) != "alias" || !isspace(clean[5])) {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    size_t name_start = clean.find_first_not_of(" \n\r\t\f\v", 5);
    if (name_start == std::string::npos) {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    size_t equal_sign_pos = clean.find('=', name_start);
    if (equal_sign_pos == std::string::npos) {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    std::string name = clean.substr(name_start, equal_sign_pos - name_start);
    std::string phrase = clean.substr(equal_sign_pos + 1);
    if (name.empty()) {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    for (char c : name) {
        if (!isalnum(c) && c != '_') {
            std::cerr << "smash error: alias: invalid alias format" << std::endl;
            return;
        }
    }
    if (phrase.size() < 2 || phrase.front() != '\'' || phrase.back() != '\'') {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    std::string command_val = phrase.substr(1, phrase.size() - 2);
    if (command_val.find('\'') != std::string::npos) {
        std::cerr << "smash error: alias: invalid alias format" << std::endl;
        return;
    }
    if (smash.isReservedCommand(name) || smash.aliasExists(name)) {
        std::cerr << "smash error: alias: " << name << " already exists or is a reserved command" << std::endl;
        return;
    }
    smash.addAlias(name, command_val);
}

void UnAliasCommand::execute() {
    if (num_args < 2) {
        std::cerr << "smash error: unalias: not enough arguments" << std::endl;
        return;
    }
    SmallShell& smash = SmallShell::getInstance();
    for (int i = 1; i < num_args; i++) {
        std::string name(args[i]);
        if (!smash.aliasExists(name)) {
            std::cerr << "smash error: unalias: " << name << " alias does not exist" << std::endl;
            return;
        }
        smash.removeAlias(name);
    }
}

void UnSetEnvCommand::execute() {
    if (num_args < 2) {
        std::cerr << "smash error: unsetenv: not enough arguments" << std::endl;
        return;
    }
    for (int i = 1; i < num_args; i++) {
        std::string var_name(args[i]);
        if (!envVarExists(var_name)) {
            std::cerr << "smash error: unsetenv: " << var_name << " does not exist" << std::endl;
            return;
        }
        removeFromEnviron(var_name);
    }
}

void GetFileTypeCommand::execute() {
    if (num_args != 2) {
        std::cerr << "smash error: getfiletype: invalid arguments" << std::endl;
        return;
    }
    struct stat file_stat;
    if (lstat(args[1], &file_stat) == -1) {
        perror("smash error: lstat failed");
        return;
    }
    std::string file_type;
    if (S_ISREG(file_stat.st_mode)) {//no switch case of struct stat type
        file_type = "regular file";
    } else if (S_ISDIR(file_stat.st_mode)) {
        file_type = "directory";
    } else if (S_ISCHR(file_stat.st_mode)) {
        file_type = "character device";
    } else if (S_ISBLK(file_stat.st_mode)) {
        file_type = "block device";
    } else if (S_ISFIFO(file_stat.st_mode)) {
        file_type = "FIFO";
    } else if (S_ISLNK(file_stat.st_mode)) {
        file_type = "symbolic link";
    } else if (S_ISSOCK(file_stat.st_mode)) {
        file_type = "socket";
    }
    std::cout << args[1] << "'s type is \"" << file_type << "\" and takes up "
              << file_stat.st_size << " bytes" << std::endl;
}


SmallShell::SmallShell() {
    prompt = "smash";
    curr_fg_pid = -1;
}

SmallShell::~SmallShell() {
}

/**
* Creates and returns a pointer to Command class which matches the given command line (cmd_line)
*/
Command *SmallShell::CreateCommand(const char *cmd_line) {
    std::string cmd_line_original(cmd_line);
    std::string resolved_alias = resolveAlias(cmd_line_original);
    const char* rsl_line = resolved_alias.c_str();
    string cmd_trimmed = _trim(string(rsl_line));
    if(cmd_trimmed.empty()) {
        return nullptr;
    }
    if (cmd_trimmed.substr(0,6) == "alias " && cmd_trimmed.find('=') != std::string::npos) {
        return new AliasCommand(rsl_line);
    }
    if (cmd_trimmed.find('>') != string::npos) {
        return new RedirectionCommand(rsl_line);
    }
    if (cmd_trimmed.find('|') != string::npos) {
        return new PipeCommand(rsl_line);
    }
    char trimmed_char[COMMAND_MAX_LENGTH+1];
    strcpy(trimmed_char,cmd_trimmed.c_str());
    _removeBackgroundSign(trimmed_char);
    cmd_trimmed = _trim(trimmed_char);
    string firstWord = cmd_trimmed.substr(0, cmd_trimmed.find_first_of(" \n\r\t\f\v"));
    int tmp = firstWord.find_first_of(WHITESPACE);
    firstWord = firstWord.substr(0,tmp);
    if (firstWord.compare("pwd") == 0) {//no switch-case for strings
        return new GetCurrDirCommand(rsl_line);
    }
    else if (firstWord.compare("showpid") == 0) {
        return new ShowPidCommand(rsl_line);
    }
    else if (firstWord.compare("chprompt") == 0) {
        return new ChpromptCommand(rsl_line);
    }
    else if (firstWord.compare("cd") == 0) {
        return new ChangeDirCommand(rsl_line);
    }
    else if (firstWord.compare("jobs") == 0) {
        return new JobsCommand(rsl_line, nullptr);
    }
    else if (firstWord.compare("fg") == 0) {
        return new ForegroundCommand(rsl_line, nullptr);
    }
    else if (firstWord.compare("quit") == 0) {
        return new QuitCommand(rsl_line, nullptr);
    }
    else if (firstWord.compare("kill") == 0) {
            return new KillCommand(rsl_line, nullptr);
    }
    else if (firstWord.compare("alias") == 0) {
            return new AliasCommand(rsl_line);
    }
    else if (firstWord.compare("unalias") == 0) {
            return new UnAliasCommand(rsl_line);
    }
    else if (firstWord.compare("unsetenv") == 0) {
            return new UnSetEnvCommand(rsl_line);
    }
    else if (firstWord.compare("getfiletype") == 0) {
            return new GetFileTypeCommand(rsl_line);
    }
    else if (firstWord.compare("whoami") == 0) {
        return new WhoAmICommand(rsl_line);
    }
    else if (firstWord.compare("du") == 0) {
        return new DiskUsageCommand(rsl_line);
    }
    else if (firstWord.compare("timeout") == 0) {//bonus!
        return new TimeoutCommand(rsl_line);
    }
    else {
        return new ExternalCommand(rsl_line);
    }
    return nullptr;
}

void SmallShell::executeCommand(const char *cmd_line) {
    jobs.removeFinishedJobs();
    std::string commandLine = cmd_line;
    Command* cmd = CreateCommand(cmd_line);
    if(cmd != nullptr) {
        cmd->setCmdOriginal(cmd_line);
        cmd->execute();
        delete cmd;
    }
    //Please note that you must fork smash process for some commands (e.g., external commands....)
}

bool SmallShell::isReservedCommand(const std::string &name) const {
    for (const auto& cmd : reserved) {
        if (cmd == name) {
            return true;
        }
    }
    return false;
}

bool SmallShell::aliasExists(const std::string &name) const {
    for (const auto& entry : aliases) {
        if (entry.first == name) {
            return true;
        }
    }
    return false;
}

void SmallShell::addAlias(const std::string &name, const std::string &cmd) {
    aliases.emplace_back(name, cmd);
}

void SmallShell::removeAlias(const std::string &name) {
    for (auto it = aliases.begin(); it != aliases.end(); it++) {
        if (it->first == name) {
            aliases.erase(it);
            return;
        }
    }
}

void SmallShell::printAliases() const {
    for (const auto& entry : aliases) {
        std::cout << entry.first << "='" << entry.second << "'" << std::endl;
    }
}

std::string SmallShell::resolveAlias(const std::string &cmd_line) const {
    std::string clean = _trim(cmd_line);
    if (clean.empty()) {
        return cmd_line;
    }
    std::string first_word;
    std::string rest;
    size_t first_space = clean.find_first_of(" \n\r\t\f\v");
    if(first_space == std::string::npos) {
        first_word = clean;
        rest = "";
    }
    else {
        first_word = clean.substr(0, first_space);
        rest = clean.substr(first_space);
    }
    bool isBack = false;
    if (!first_word.empty() && first_word.back() == '&' && rest.empty()) {
        first_word.pop_back();
        isBack = true;
    }
    for (const auto& entry : aliases) {
        if (entry.first == first_word) {
            if(isBack) {
                return entry.second + rest +  "&";
            }
            return entry.second + rest +  "";
        }
    }
    return cmd_line;
}

void SmallShell::addTimeout(pid_t pid, int duration, const std::string &orig_cmd) {
    time_t end_time = time(nullptr) + duration;
    timeouts.emplace_back(pid, end_time, orig_cmd);
    updateNextAlarm();
}

void SmallShell::handleAlarm() {
    time_t now = time(nullptr);
    for (auto it = timeouts.begin(); it != timeouts.end(); ) {
        if (it->end_time <= now) {
            int status;
            pid_t res = waitpid(it->pid, &status, WNOHANG);
            if (res == 0) {
                if (kill(it->pid, SIGKILL) != -1) {
                    std::cout << "smash: " << it->cmd_line << " timed out!" << std::endl;
                    if (curr_fg_pid == it->pid) {
                        curr_fg_pid = -1;
                    }
                    jobs.removeJobByPid(it->pid);
                }
                else{
                    perror("smash error: kill failed");
                }
            }
            else {
                jobs.removeJobByPid(it->pid);
            }
            it = timeouts.erase(it);
        }
        else {
            it++;
        }
    }
    updateNextAlarm();
}

void SmallShell::updateNextAlarm() {
    if (timeouts.empty()) {
        return;
    }
    time_t now = time(nullptr);
    time_t fin = timeouts.front().end_time;
    for (const auto& entry : timeouts) {
        if (entry.end_time < fin) {
            fin = entry.end_time;
        }
    }
    int remain = static_cast<int>(fin - now);
    if (remain <= 0) {
        remain = 1;
    }
    alarm(remain);
}
