#include "dialogues.h"

// Global variable to stop the while loops in case the user terminates the process
volatile bool app_running = true;

// Reciever function to read and sleep 
void* receiver_routine(void* arg) {
    Dialogue* dialogue = (Dialogue*)arg;
    
    // Get the number in the sequence of the last message sent 
    int my_last_seq = get_latest_sequence_id(dialogue);

    while (app_running) {
        // Read possible new messages
        read_messages(dialogue, &my_last_seq);

        // Small sleep timer to help alleviate CPU workload
        // Here my_last_seq could be behind globalSequenceId as other processes continue as it sleeps
        usleep(100000); 
    }
    return NULL;
}

// Registering a new user
void register_process(SharedMemory* shm) {
    sem_wait(&shm->memLock);

    shm->activeProcesses++;     // Increment the processes running

    sem_post(&shm->memLock);
}

// Unregistering a user
bool unregister_process(SharedMemory* shm) {
    bool lastProcess = false;

    sem_wait(&shm->memLock);

    shm->activeProcesses--;     // Decrement the processes running

    // If this is the last user remaining unregistering then we mark it to destroy the shared memory
    if (shm->activeProcesses == 0) lastProcess = true;

    sem_post(&shm->memLock);
    
    // Detach the process from the shared memory
    detach_shared_memory(shm);

    // Return whether or not this was the last process
    return lastProcess;
}

int main() {
    const char* roomName= "/chat";
    SharedMemory* shm = NULL;
    
    // Memory Initialization
    get_shared_memory(&shm, roomName);
    register_process(shm);

    printf("Available Dialogues (Active/Inactive):\n");

    printf("\n--- ACTIVE CHAT ROOMS ---\n");
    bool existActive = false;
    
    // Looking for any active dialogues to show the user that he can join
    for (int i = 0; i < MAX_DIALOGUES; i++) {

        // If there are active rooms, then print their Id to join and the amount of participants it has
        if (shm->totalDialogues[i].isDialogueActive) {
            printf("> Room ID: %d (Participants: %d)\n", shm->totalDialogues[i].dialogueId, shm->totalDialogues[i].participantsNum);
            existActive = true;
        }
    }

    // If there are no active rooms print this message
    if (!existActive)
        printf("(No active rooms found. You can create the first one)\n");

    printf("-----------------------------------------------------\n");

    printf("Enter the ID of the dialogue you would wish to join or create your own: ");
    
    int dialogueId = -1;
    
    // scan the stdin for the user's input and stop if it's not an integer
    if (!fscanf(stdin, "%d", &dialogueId)) exit(1);

    getchar();      // Clear the '\n' character at the end

    // Check if the ID given is a positive integer
    if (dialogueId < 0) {
        printf("Invalid ID.\n");
        unregister_process(shm);
        exit(1);
    }

    // Get the dialogue that the user either found or created
    Dialogue* chosenDialogue = find_or_create_dialogue(shm, dialogueId);

    // Check if there wasn't enough space for a dialogue
    if (chosenDialogue == NULL)
        fprintf(stderr, "No more space for dialogues\n");

    // Join the dialogue
    join_dialogue(chosenDialogue);

    // If the dialogue was not just created throw a "system" message
    if (chosenDialogue->participantsNum != 1)
        printf("[SYSTEM] Joined dialogue with id %d. Type 'TERMINATE' to leave.\n", dialogueId);

    //  Crete the reciever thread
    pthread_t rx_thread;
    if (pthread_create(&rx_thread, NULL, receiver_routine, (void*)chosenDialogue) != 0) {
        perror("Failed to create receiver thread");
        leave_dialogue(chosenDialogue);
        unregister_process(shm);
        exit(1);
    }

    // Sender thread message
    char buffer[MAX_MESSAGE_SIZE];
    
    while (app_running) {
        
        // Read from the stdin the message the user gave and input it into the buffer
        if (fgets(buffer, sizeof(buffer), stdin) == NULL) break;

        // Remove the '\n' at the end
        buffer[strcspn(buffer, "\n")] = 0;

        // Check if the user wants to terminate the process
        if (strcmp(buffer, "TERMINATE") == 0 || strcmp(buffer, "") == 0) {
            app_running = false;        // Stop the loop
            break;
        }

        // Send the message
        send_message(chosenDialogue, buffer, getpid());
    }

    printf("Exiting dialogue...\n");
    
    // Join the thread to finish it
    pthread_join(rx_thread, NULL);

    // Leave the dialogue
    leave_dialogue(chosenDialogue);

    // Unreguster the process and check if we need to destroy the shared memory
    bool lastProcess = unregister_process(shm);

    if (lastProcess) {
        printf("Last user left. Destroying shared memory.\n");
        destroy_shared_memory(roomName);
    }

    return 0;
}