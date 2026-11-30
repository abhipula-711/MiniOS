/* process.h - process table (PCB records) and management menu. */
#ifndef PROCESS_H
#define PROCESS_H

#include <time.h>

#define MAX_PROCESSES 100

typedef enum { PS_NEW, PS_READY, PS_RUNNING, PS_WAITING, PS_TERMINATED } ProcState;

typedef struct {
    int pid;
    char name[16];
    int arrival;
    int burst;
    int priority; /* lower number = higher priority */
    ProcState state;
    time_t created;
} Process;

void process_menu(void);
const char *process_state_name(ProcState s);

/* Accessors used by other modules (system info, scheduler). */
int process_count(void);           /* number of records in the table */
const Process *process_at(int idx);
int process_total_created(void);
int process_active(void);          /* not TERMINATED */
int process_terminated(void);

#endif
