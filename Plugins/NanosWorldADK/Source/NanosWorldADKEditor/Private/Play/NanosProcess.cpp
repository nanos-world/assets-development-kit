#include "Play/NanosProcess.h"
#include "HAL/PlatformProcess.h"

FNanosProcess::~FNanosProcess()
{
	Kill();
}

bool FNanosProcess::Launch(const FString& Exe, const FString& Arguments, const FString& WorkingDir)
{
	Kill();

	void* OutputWrite = nullptr;
	void* InputRead = nullptr;

	// The child writes to OutputWrite and reads InputRead, the ends kept here aren't inherited
	const bool bPipes = FPlatformProcess::CreatePipe(OutputRead, OutputWrite) && FPlatformProcess::CreatePipe(InputRead, InputWrite, true);

	if (bPipes)
		Process = FPlatformProcess::CreateProc(*Exe, *Arguments, false, true, true, nullptr, 0, *WorkingDir, OutputWrite, InputRead);

	// The child has its own copies now, and keeping ours would hide that it stopped reading or writing
	FPlatformProcess::ClosePipe(nullptr, OutputWrite);
	FPlatformProcess::ClosePipe(InputRead, nullptr);

	if (!Process.IsValid())
	{
		Close();
		return false;
	}

	return true;
}

TOptional<int32> FNanosProcess::Poll(TFunctionRef<void(const FString& Line)> OnLine)
{
	if (!Process.IsValid())
		return {};

	const bool bRunning = FPlatformProcess::IsProcRunning(Process);

	// Read after the running check, so the last lines of an exited process aren't lost
	ReadLines(OnLine);

	if (bRunning)
		return {};

	if (!PartialLine.IsEmpty())
		OnLine(PartialLine);

	int32 ReturnCode = 0;
	FPlatformProcess::GetProcReturnCode(Process, &ReturnCode);
	Close();
	return ReturnCode;
}

bool FNanosProcess::SendCommand(const FString& Command)
{
	return Process.IsValid() && FPlatformProcess::WritePipe(InputWrite, Command);
}

void FNanosProcess::Kill()
{
	if (!Process.IsValid())
		return;

	if (FPlatformProcess::IsProcRunning(Process))
	{
		FPlatformProcess::TerminateProc(Process, true);
		FPlatformProcess::WaitForProc(Process);
	}

	Close();
}

void FNanosProcess::ReadLines(TFunctionRef<void(const FString& Line)> OnLine)
{
	PartialLine += FPlatformProcess::ReadPipe(OutputRead);

	int32 BreakIndex;

	while (PartialLine.FindChar(TEXT('\n'), BreakIndex))
	{
		FString Line = PartialLine.Left(BreakIndex);
		PartialLine.RightChopInline(BreakIndex + 1);
		Line.RemoveFromEnd(TEXT("\r"));
		OnLine(Line);
	}
}

void FNanosProcess::Close()
{
	if (Process.IsValid())
		FPlatformProcess::CloseProc(Process);

	FPlatformProcess::ClosePipe(OutputRead, InputWrite);
	OutputRead = InputWrite = nullptr;
	PartialLine.Reset();
}
