// Ver: 20-10-2026
#ifndef SMASH_COMMAND_H_
#define SMASH_COMMAND_H_

#include <list>
#include <vector>
#include <unistd.h>
#include <iostream>
#include <string>
#include <utility>
#include <signal.h>

#define COMMAND_MAX_LENGTH (200)
#define COMMAND_MAX_ARGS (20)

class Command {
protected:
    char* args[COMMAND_MAX_ARGS + 1];
    int num_args;
    std::string cmd_line;
    std::string cmd_original;
public:
    Command(const char *cmd_line);

    virtual ~Command();

    virtual void execute() = 0;

    //virtual void prepare();
    //virtual void cleanup();
    std::string getCmdLine() {return cmd_line;}
    void setCmdOriginal(std::string original){cmd_original=original;}
    std::string getCmdOriginal() {return cmd_original;}
};

class BuiltInCommand : public Command {
public:
    BuiltInCommand(const char *cmd_line) : Command(cmd_line){}

    virtual ~BuiltInCommand() {
    }
};

class ExternalCommand : public Command {
    int timeout_dur = -1;
public:
    ExternalCommand(const char *cmd_line):Command(cmd_line){}

    virtual ~ExternalCommand() {
    }

    void execute() override;

    void setTimeout(int dur) {timeout_dur = dur;}
};


class RedirectionCommand : public Command {
public:
    explicit RedirectionCommand(const char *cmd_line):Command(cmd_line){}

    virtual ~RedirectionCommand() {
    }

    void execute() override;
};

class PipeCommand : public Command {
public:
    PipeCommand(const char *cmd_line):Command(cmd_line){}

    virtual ~PipeCommand() {
    }

    void execute() override;
};

class DiskUsageCommand : public Command {
public:
    DiskUsageCommand(const char *cmd_line):Command(cmd_line){}

    virtual ~DiskUsageCommand() {
    }

    void execute() override;
};

class WhoAmICommand : public Command {
public:
    WhoAmICommand(const char *cmd_line):Command(cmd_line){}

    virtual ~WhoAmICommand() {
    }

    void execute() override;
};


class TimeoutCommand : public Command {
public:
    TimeoutCommand(const char *cmd_line):Command(cmd_line){}

    virtual ~TimeoutCommand() {
    }

    void execute() override;
};

class ChangeDirCommand : public BuiltInCommand {
public:
    ChangeDirCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~ChangeDirCommand() {
    }

    void execute() override;
};

class GetCurrDirCommand : public BuiltInCommand {
public:
    GetCurrDirCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~GetCurrDirCommand() {
    }

    void execute() override;
};

class ShowPidCommand : public BuiltInCommand {
public:
    ShowPidCommand(const char *cmd_line):BuiltInCommand(cmd_line){}
    virtual ~ShowPidCommand() {}
    void execute() override {
        std::cout <<"smash pid is "<<getpid()<<std::endl;
    }
};

class ChpromptCommand : public BuiltInCommand {
public:
    ChpromptCommand(const char *cmd_line):BuiltInCommand(cmd_line){}
    virtual ~ChpromptCommand() {}
    void execute() override;
};

class JobsList;

class QuitCommand : public BuiltInCommand {
public:
    QuitCommand(const char *cmd_line, JobsList *jobs):BuiltInCommand(cmd_line){}

    virtual ~QuitCommand() {
    }

    void execute() override;
};

class JobsList {
public:
    class JobEntry {
    public:
        int jobID;
        pid_t pid;
        std::string cmd_line;
        bool is_stopped;
        JobEntry(int jobID, pid_t pid, const std::string& cmd_line, bool is_stopped = false)
            : jobID(jobID), pid(pid), cmd_line(cmd_line), is_stopped(is_stopped) {}
    };

    std::list<JobEntry> jobs;

    JobsList()=default;

    ~JobsList()=default;

    void addJob(Command *cmd, pid_t pid, bool isStopped = false);

    void printJobsList();

    void killAllJobs();

    void removeFinishedJobs();

    JobEntry *getJobById(int jobId);

    void removeJobById(int jobId);

    JobEntry *getLastJob(int *lastJobId);

    JobEntry *getLastStoppedJob(int *jobId);

    void removeJobByPid(pid_t pid);
};

class JobsCommand : public BuiltInCommand {
public:
    JobsCommand(const char *cmd_line, JobsList *jobs):BuiltInCommand(cmd_line){}

    virtual ~JobsCommand() {
    }

    void execute() override;
};

class KillCommand : public BuiltInCommand {
public:
    KillCommand(const char *cmd_line, JobsList *jobs):BuiltInCommand(cmd_line){}

    virtual ~KillCommand() {
    }

    void execute() override;
};

class ForegroundCommand : public BuiltInCommand {
public:
    ForegroundCommand(const char *cmd_line, JobsList *jobs):BuiltInCommand(cmd_line){}

    virtual ~ForegroundCommand() {
    }

    void execute() override;
};

class AliasCommand : public BuiltInCommand {
public:
    AliasCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~AliasCommand() {
    }

    void execute() override;
};

class UnAliasCommand : public BuiltInCommand {
public:
    UnAliasCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~UnAliasCommand() {
    }

    void execute() override;
};

class UnSetEnvCommand : public BuiltInCommand {
public:
    UnSetEnvCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~UnSetEnvCommand() {
    }

    void execute() override;
};

class GetFileTypeCommand : public BuiltInCommand {
public:
    GetFileTypeCommand(const char *cmd_line):BuiltInCommand(cmd_line){}

    virtual ~GetFileTypeCommand() {
    }

    void execute() override;
};

class SmallShell {
    std::string prompt;
    std::string lastCd;

    JobsList jobs;

    volatile sig_atomic_t curr_fg_pid;
    std::string curr_fg_cmd;

    std::vector<std::pair<std::string, std::string>> aliases;
    std::vector<std::string> reserved = {
        "chprompt", "showpid", "pwd", "cd", "jobs", "fg", "quit", "kill",
        "alias", "unalias", "unsetenv", "getfiletype", "du", "whoami", "timeout"
    };

public://need the timeouts list to know this struct, but it needs to be public
    struct TimeoutEntry {//help struct for timeout command
        pid_t pid;
        time_t end_time;
        std::string cmd_line;
        TimeoutEntry(pid_t pid, time_t end_time, const std::string& cmd_line)
            :pid(pid), end_time(end_time), cmd_line(cmd_line) {}
    };

private:
    std::list<TimeoutEntry> timeouts;

    SmallShell();

public:
    Command *CreateCommand(const char *cmd_line);
    SmallShell(SmallShell const &) = delete; // disable copy ctor
    void operator=(SmallShell const &) = delete; // disable = operator
    static SmallShell &getInstance() // make SmallShell singleton
    {
        static SmallShell instance; // Guaranteed to be destroyed.
        // Instantiated on first use.
        return instance;
    }

    ~SmallShell();

    void executeCommand(const char *cmd_line);
    std::string getPrompt(){return prompt;}
    void setPrompt(const std::string& prompt){this->prompt=prompt;}
    std::string getLastCd(){return lastCd;}
    void setLastCd(const std::string& lastCd){this->lastCd=lastCd;}
    JobsList& getJobs() {return jobs;}
    volatile sig_atomic_t getCurrFgPid() const {return curr_fg_pid;}
    void setCurrFgPid(pid_t pid) {
        curr_fg_pid = pid;
        curr_fg_cmd = "";
    }
    void setCurrFgPid(pid_t pid, std::string job_cmd) {
        curr_fg_pid = pid;
        curr_fg_cmd = job_cmd;
    }
    std::string getCurrFgCmd() const {return curr_fg_cmd;}

    bool isReservedCommand(const std::string& name) const;
    bool aliasExists(const std::string& name) const;
    void addAlias(const std::string& name, const std::string& cmd);
    void removeAlias(const std::string& name);
    void printAliases() const;
    std::string resolveAlias(const std::string& cmd_line) const;

    void addTimeout(pid_t pid, int duration, const std::string& orig_cmd);
    void handleAlarm();
    void updateNextAlarm();
};

#endif //SMASH_COMMAND_H_
