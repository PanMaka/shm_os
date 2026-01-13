#include "dialogues.h"

void get_shared_memory(SharedMemory** shm, const char *shmName) {
    // File descriptor
    int fd;

    // Creator flag
    bool creator = false;

    // Opening shared memory
    fd = shm_open(shmName, O_CREAT | O_RDWR | O_EXCL, 0666);

    /**
     * If fd != -1 that means shm_open is run for the first time as
     * 0_EXCL only allows a memory space to be initialized once
     */
    if (fd != -1) {
        
        // We are on the creator
        creator = true;

        // Creator sets the memory size
        if (ftruncate(fd, sizeof(SharedMemory)) == -1) {
            perror("ftruncate failed");
            exit(1);
        }
    } else {
        /**
         * If fd = -1, there may be two explanations
         * Either the memory already exists which means another user is joining (EEXIST)
         * Or something else has gone wrong
         */
        if (errno == EEXIST) {
            
            // Re-opening for a non creator
            fd = shm_open(shmName, O_RDWR, 0666);
            if (fd == -1) {
                perror("Could not open existing memory");
                exit(1);
            }
        } else {
            perror("shm_open failed");
            exit(1);
        }
    }

    // Both creators and non-creators have to map the memory
    void* shmMap = mmap(NULL, sizeof(SharedMemory), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    if (shmMap == MAP_FAILED) {
        perror("mmap failed");
        exit(1);
    }
    
    close(fd); // Closing the file descriptor

    // Assigning allocated memory to our struct
    *shm = (SharedMemory*)shmMap;

    // If we are on the creator
    if (creator) {

        // Clean memory and put 0s everywhere (This needs to happen only once)
        memset(*shm, 0, sizeof(SharedMemory));
        
        // Initializing the semaphore only on the creator
        if (sem_init(&((*shm)->memLock), 1, 1) == -1) {
            perror("Semaphore init failed");
            exit(1);
        }

        // Set active Processes 
        (*shm)->activeProcesses = 0;

        for (int i = 0; i < MAX_DIALOGUES; i++) {
            
            // Initialize semaphore for each dialogue
            if (sem_init(&((*shm)->totalDialogues[i].dialogueLock), 1, 1) == -1) {
                perror("Failed Dialogue initialization");
                exit(1);
            }

            // Assign dialogue values
            (*shm)->totalDialogues[i].dialogueId = i;
            (*shm)->totalDialogues[i].participantsNum = 0;
            (*shm)->totalDialogues[i].head = 0;
            (*shm)->totalDialogues[i].tail = 0;
            (*shm)->totalDialogues[i].globalSequenceNumber = 1;
            (*shm)->totalDialogues[i].isDialogueActive = false;
        }
    }
}

int detach_shared_memory(SharedMemory* shm) {

    // Error handling
    if (shm == NULL)
        return -1;

    // Unmap the memory and check if it worked
    if (munmap(shm, sizeof(SharedMemory)) == -1) {
        perror("munmap failed");
        return -1;
    }

    return 0;
}

int destroy_shared_memory(const char* name) {

    // Delete the name from the memory
    if (shm_unlink(name) == -1) {
        perror("shm_unlink failed");
        return -1;
    }

    printf("Shared memory '%s' unlinked successfully.\n", name);
    return 0;
}

Dialogue* find_or_create_dialogue(SharedMemory *shm, int requestedId) {

    Dialogue *freeDialogue = NULL;
    Dialogue *foundDialogue = NULL;

    // Lock shared memory
    sem_wait(&shm->memLock);

    // Search inside the dialogue array
    for (int i = 0; i < MAX_DIALOGUES; i++) {
        
        // If the "room" is active and the dialogue ID matches the ID the user inserted
        if (shm->totalDialogues[i].isDialogueActive && shm->totalDialogues[i].dialogueId == requestedId) {
            foundDialogue = &shm->totalDialogues[i];
            break;
        }

        // Keep the first space that we find empty
        if (!shm->totalDialogues[i].isDialogueActive && freeDialogue == NULL) {
            freeDialogue = &shm->totalDialogues[i];
        }
    }

    // If a room with the ID exists unlock the semaphore and return that dialogue
    if (foundDialogue != NULL) {
        sem_post(&shm->memLock);
        return foundDialogue;

    } else if (freeDialogue != NULL) {

        // If there is space but no  dialogue was found then we create it with the ID the user provided
        freeDialogue->dialogueId = requestedId;
        freeDialogue->isDialogueActive = true;
        freeDialogue->participantsNum = 0;
        freeDialogue->head = 0;
        freeDialogue->tail = 0;
        freeDialogue->globalSequenceNumber = 1;
        
        // Print the id of the dialogue
        printf("[SYSTEM] Created new room with ID: %d\n", requestedId);

        // unlock semaphore and return the new created dialogue
        sem_post(&shm->memLock);
        return freeDialogue;
    }

    // In this case there is just no space for another dialogue
    sem_post(&shm->memLock);
    return NULL;
}

void join_dialogue(Dialogue *dialogue) {

    // Lock the dialogue and increment the participants number
    sem_wait(&dialogue->dialogueLock);

    dialogue->participantsNum++;        // Increment the participants of the dialogue
    
    sem_post(&dialogue->dialogueLock);
}

void leave_dialogue(Dialogue *dialogue) {

    sem_wait(&dialogue->dialogueLock);

    dialogue->participantsNum--;        // Decrement the participants of the dialogue

    // Deactivate the dialogue if it runs out of participants
    if (dialogue->participantsNum == 0)
        dialogue->isDialogueActive = false;
    
    sem_post(&dialogue->dialogueLock);
}

void send_message(Dialogue *dialogue, char *text, pid_t senderId) {

    sem_wait(&dialogue->dialogueLock);

    // Increment the head and mod the max messages allowed so it loops back to zero after reaching MAX_MESSAGES_IN_HISTORY
    int next_head = (dialogue->head + 1) % MAX_MESSAGES_IN_HISTORY;

    // Do the same to the tail in case the head is about to overwrite it
    if (next_head == dialogue->tail) 
        dialogue->tail = (dialogue->tail + 1) % MAX_MESSAGES_IN_HISTORY;

    // Pointer to where the message will be placed at for readability
    Message *msg = &dialogue->historyMessages[dialogue->head];
    
    // Edit the message's new variables
    msg->senderId = senderId;
    msg->sequenceId = dialogue->globalSequenceNumber;
    msg->isActive = true;

    // Everyone will read this message other than the sender so all participants - 1
    msg->readersRemaining = dialogue->participantsNum - 1; 

    // Insert the user's message into it's position on the array
    strncpy(msg->message, text, MAX_MESSAGE_SIZE - 1);
    msg->message[MAX_MESSAGE_SIZE - 1] = '\0'; // Make sure there is '\0' at the end

    // Update the head and the global sequence
    dialogue->head = next_head;
    dialogue->globalSequenceNumber++;

    // Unlock
    sem_post(&dialogue->dialogueLock);
}

void read_messages(Dialogue *dialogue, int *myLastSequence) {

    sem_wait(&dialogue->dialogueLock);

    // Start from the last read message in the dialogue
    int i = dialogue->tail;

    // Stop when i reaches the head
    while (i != dialogue->head) {
        
        // Extract the messages into a pointer
        Message *msg = &dialogue->historyMessages[i];

        // If the message is active and the process sequence is behind (e.g. messages were sent while it was sleeping)
        if (msg->isActive && msg->sequenceId > *myLastSequence) {
            
            // Update the process sequence number
            *myLastSequence = msg->sequenceId;

            // If the process is not the one that sent the message then read it and decrement the readers left
            if (msg->readersRemaining > 0 && msg->senderId != getpid())
                msg->readersRemaining--;

            // Print the message with the sender's pid
            if (msg->senderId != getpid()) {
                printf("User %d: %s", msg->senderId, msg->message);
                fflush(stdout);
                
                // Insert '\n' if it isn't there
                if (msg->message[strlen(msg->message)-1] != '\n')
                    printf("\n");
            }
        }

        // Increment i and loop on MAX_MESSAGES_IN_HISTORY
        i = (i + 1) % MAX_MESSAGES_IN_HISTORY;
    }

    // Check if the message needs to be garbaged and the tail moved
    garbage_collect_messages(dialogue);

    // Unlock
    sem_post(&dialogue->dialogueLock);
}

void garbage_collect_messages(Dialogue *dialogue) {

    // While tail is not the same as head
    while (dialogue->tail != dialogue->head) {
        
        // Extract the message
        Message *oldestMsg = &dialogue->historyMessages[dialogue->tail];

        // If every process in the dialogue has read the message or the message is still active
        if (oldestMsg->readersRemaining <= 0 || !oldestMsg->isActive) {
            
            // Deactivate the message
            oldestMsg->isActive = false;

            // Increment the tail to the next message in line keeping in mind MAX_MESSAGES_IN_HISTORY
            dialogue->tail = (dialogue->tail + 1) % MAX_MESSAGES_IN_HISTORY;

        } else {
            // If a message has readers left or is active then we shouldn't continue
            // the loop as every message after that will be okay
            break; 
        }
    }
}

int get_latest_sequence_id(Dialogue *dialogue) {

    int lastId = 0;

    sem_wait(&dialogue->dialogueLock);

    // Sequence Number the process is at
    lastId = dialogue->globalSequenceNumber - 1;

    sem_post(&dialogue->dialogueLock);

    return lastId;
}