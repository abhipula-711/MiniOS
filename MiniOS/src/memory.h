/* memory.h - fixed-partition memory allocation simulator. */
#ifndef MEMORY_H
#define MEMORY_H

typedef struct {
    int configured;   /* 1 once total memory and blocks are defined */
    int total;        /* total memory (KB) */
    int blocks;       /* number of partitions */
    int allocated;    /* partitions currently in use */
    int used;         /* KB inside allocated partitions */
    int free_blocks;  /* KB inside free partitions */
    int unpartitioned;/* KB not assigned to any partition */
    double utilization; /* used / total * 100 */
} MemStats;

void memory_menu(void);
void mem_get_stats(MemStats *out);

#endif
