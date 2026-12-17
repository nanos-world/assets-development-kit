#pragma once

#include "CoreMinimal.h"

// A child process started without a window (the cook, the nanos world server), its output read line by line and commands written to its input
class FNanosProcess
{
public:
	~FNanosProcess();

	bool Launch(const FString& Exe, const FString& Arguments, const FString& WorkingDir);

	// Reads the output written since the last call, calling OnLine for each complete line; returns the exit code once the process has exited
	TOptional<int32> Poll(TFunctionRef<void(const FString& Line)> OnLine);

	// Writes a line to the process's input, e.g. a server console command
	bool SendCommand(const FString& Command);

private:
	// Kills the process (and its children) and waits for it to exit, so a server's port is free
	void Kill();

	void ReadLines(TFunctionRef<void(const FString& Line)> OnLine);
	void Close();

	FProcHandle Process;

	// The ends kept by the editor, the child's ends are closed once it has inherited them
	void* OutputRead = nullptr;
	void* InputWrite = nullptr;

	// Output after the last line break, completed by the next read
	FString PartialLine;
};
