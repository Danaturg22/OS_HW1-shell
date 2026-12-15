#include <iostream>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include "Commands.h"
#include "signals.h"

int main(int argc, char *argv[]) {
    struct sigaction sig_int;
    sig_int.sa_handler = ctrlCHandler;
    sigemptyset(&sig_int.sa_mask);
    sig_int.sa_flags = SA_RESTART;
    if (sigaction(SIGINT, &sig_int, nullptr) == -1) {
        perror("smash error: failed to set ctrl-C handler");
    }

    struct sigaction sig_alarm;
    sig_alarm.sa_handler = alarmHandler;
    sigemptyset(&sig_alarm.sa_mask);
    sig_alarm.sa_flags = SA_RESTART;
    if (sigaction(SIGALRM, &sig_alarm, nullptr) == -1) {
        perror("smash error: failed to set alarm handler");
    }

    SmallShell &smash = SmallShell::getInstance();
    while (true) {
        std::cout << smash.getPrompt() << "> ";
        std::string cmd_line;
        std::getline(std::cin, cmd_line);
        if(std::cin.eof()) {
            break;
        }
        smash.executeCommand(cmd_line.c_str());
    }
    return 0;
}