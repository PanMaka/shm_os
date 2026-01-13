CC = gcc

CFLAGS = -O3 -g -Wall

LIBS = -lpthread -lrt

TARGET = chat

OBJS = main.o dialogues.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LIBS)

main.o: main.c dialogues.h
	$(CC) $(CFLAGS) -c main.c

dialogues.o: dialogues.c dialogues.h
	$(CC) $(CFLAGS) -c dialogues.c

clean:
	rm -f $(TARGET) $(OBJS)

run: $(TARGET)
	./$(TARGET)