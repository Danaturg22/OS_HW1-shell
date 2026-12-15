#include <iostream>
#include <signal.h>
#include "signals.h"
#include "Commands.h"

using namespace std;

void ctrlCHandler(int sig_num) {
    std::cout<<"smash: got ctrl-C"<<std::endl;
    SmallShell& smash = SmallShell::getInstance();
    pid_t fouregpid = smash.getCurrFgPid();
    if(fouregpid != -1) {   //there is someone running
        if (kill(fouregpid, SIGKILL) != -1) {
            smash.setCurrFgPid(-1);
            std::cout<<"smash: process "<<fouregpid<<" was killed"<<std::endl;
        }
        else {
            perror("smash error: kill failed");
        }
    }
}

void alarmHandler(int sig_num) {
    std::cout << "smash: got an alarm" << std::endl;
    SmallShell::getInstance().handleAlarm();
}