/**
 * @file GameQATestTypes.h
 * @brief 시스템별 테스트의 공통 표시 상태와 결과 집계 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"

namespace GameQA
{
	enum class EGameQATestState : uint8
	{
		Waiting,
		Preparing,
		Running,
		Passed,
		Failed,
		TimedOut,
		Aborted,
		Skipped,
		Unknown
	};

	inline const char* GetStatusLabel(EGameQATestState State)
	{
		switch (State)
		{
		case EGameQATestState::Waiting: return "Not Run";
		case EGameQATestState::Preparing: return "Preparing";
		case EGameQATestState::Running: return "Running";
		case EGameQATestState::Passed: return "Passed";
		case EGameQATestState::Failed: return "Failed";
		case EGameQATestState::TimedOut: return "Timed Out";
		case EGameQATestState::Aborted: return "Aborted";
		case EGameQATestState::Skipped: return "Skipped";
		default: return "Unknown";
		}
	}

	inline bool IsFailure(EGameQATestState State)
	{
		return State == EGameQATestState::Failed || State == EGameQATestState::TimedOut;
	}

	inline bool IsActiveState(EGameQATestState State)
	{
		return State == EGameQATestState::Preparing || State == EGameQATestState::Running;
	}

	inline bool IsTerminalStage(EGameQATestState State)
	{
		return State == EGameQATestState::Passed || IsFailure(State)
			|| State == EGameQATestState::Aborted || State == EGameQATestState::Skipped;
	}

	/** 러너에서 관측한 진단의 스냅샷. 실행이나 판정 로직을 소유하지 않습니다. */
	struct FGameQATestDiagnostic
	{
		EGameQATestState LastStage = EGameQATestState::Waiting;
		FGuid ExecutionId;
		float ElapsedSeconds = 0.f;
		float TimeoutSeconds = 0.f;
		bool bCleanupSucceeded = true;
		FString Summary;
		FString LiveDetail;
	};

	struct FGameQATestCounts
	{
		int32 Passed = 0;
		int32 Failed = 0;
		int32 TimedOut = 0;
		int32 Aborted = 0;
		int32 Skipped = 0;
		int32 Pending = 0;
		int32 Running = 0;
		int32 Unknown = 0;

		void Add(EGameQATestState State)
		{
			switch (State)
			{
			case EGameQATestState::Passed: ++Passed; break;
			case EGameQATestState::Failed: ++Failed; break;
			case EGameQATestState::TimedOut: ++TimedOut; break;
			case EGameQATestState::Aborted: ++Aborted; break;
			case EGameQATestState::Skipped: ++Skipped; break;
			case EGameQATestState::Waiting: ++Pending; break;
			case EGameQATestState::Preparing:
			case EGameQATestState::Running: ++Running; break;
			default: ++Unknown; break; // 알 수 없는 상태는 종료나 성공으로 집계하지 않습니다.
			}
		}

		int32 Completed() const { return Passed + Failed + TimedOut + Aborted + Skipped; }
	};
}
