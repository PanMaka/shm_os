#ifndef DIALOGUES_H
#define DIALOGUES_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include <errno.h>
#include <signal.h>

#include <pthread.h>

#include <unistd.h>
#include <semaphore.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define MAX_MESSAGE_SIZE 4096
#define MAX_MESSAGES_IN_HISTORY 20
#define MAX_DIALOGUES 20

typedef struct {
    pid_t senderId;                                     /*The id of the participant that sent the message*/
    size_t messageSize;                                 /*The size of the message*/
    int sequenceId;                                     /*The last message that was sent when the user tried to read (Ensures processes that are far behind in messages know if they are looking at really old messages)*/
    int readersRemaining;                               /*Number of participants that haven't readen the message*/
    bool isActive;                                      /*Check if a dialogue is handling a new message or not*/
    char message[MAX_MESSAGE_SIZE];                     /*Array that holds the size of the message*/
} Message;

typedef struct {
    int dialogueId;                                     /*The distinct id of the dialogue*/
    int participantsNum;                                /*Number of participants in the dialogue*/
    int head;                                           /*Holds the place where the next message will be placed at inside the array*/
    int tail;                                           /*Holds the position where the last message in the array is located at, which is determined by how many participants have not yet read that message*/
    int globalSequenceNumber;                           /*Shows the line of messages (essentially total messages sent) of the dialogue*/
    bool isDialogueActive;                              /*Check if the shared memory is handling*/
    sem_t dialogueLock;                                 /*Locks and Unlocks the dialogue for any change*/
    Message historyMessages[MAX_MESSAGES_IN_HISTORY];   /*Array of the messages that a new participant can see in history*/
} Dialogue;

typedef struct {
    int activeProcesses;                                /*Holds the amount of processes running, when it reaches 0 we destroy the shared memory*/
    sem_t memLock;                                      /*Locks the memory in case a new dialogue happens*/
    Dialogue totalDialogues[MAX_DIALOGUES];             /*Array of the dialogues that exist in the shared memory space*/
} SharedMemory;


/**
 * @brief This function returns a pointer to the shared memory allocated for the program
 */
void get_shared_memory(SharedMemory** shm, const char *shmName);

/**
 * @brief This function detaches the program's shared memory
 */
int detach_shared_memory(SharedMemory *shm);

/**
 * @brief This function destroys the shared memory
 */
int destroy_shared_memory(const char *shmName);

/**
 * @brief This function tries to find a dialogue a user requested to get into and if it doesn't "exist", it creates it and returns a pointer to that Dialogue
 */
Dialogue* find_or_create_dialogue(SharedMemory *shm, int dialogueId);

/**
 * @brief This function has the user join a dialogue
 */
void join_dialogue(Dialogue *dialogue);

/**
 * @brief This function has a user leave the dialogue he was into
 */
void leave_dialogue(Dialogue *dialogue);

/**
 * @brief This function sends a message in the dialogue for all participants to read
 */
void send_message(Dialogue *dialogue, char *message, pid_t senderId);

/**
 * @brief This function reads one or more messages, usually one, but there are exceptions
 */
void read_messages(Dialogue *dialogue, int *myLastSequence);

/**
 * @brief This function is dedicated to dump all old messages
 */
void garbage_collect_messages(Dialogue *dialogue);

/**
 * @brief This function get's the latest sequence id for a user
 */
int get_latest_sequence_id(Dialogue *dialogue);

#endif