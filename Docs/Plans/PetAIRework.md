# Pet AI 재설계 및 이행 계획

기준선 2026-12-06 KST · main 기준 커밋 `b5341ca` · **P00 COMPLETE · P01 COMPLETE · P02 COMPLETE · P03 COMPLETE · P04 COMPLETE · P05 PLANNED**

[계획 가이드](../Guides/PetAIReworkPlanning.md)의 R01–R13 및 D01–D08을 확정 정책의 원본으로 사용한다. F01–F05는 확장 계약이다. 가이드는 확정 정책을, 이 문서는 기술 기본안과 검증을 관리한다. Proposed 이름·내부 자료구조·엔진 Task·시험 모듈 구성은 근거에 따라 선택한다. 단계별 구현·변경 승인에는 AGENTS.md를 적용하며 문서가 추가 승인 절차를 만들지 않는다.

## Part I. 전체 설계

### 1. 요약

플레이어는 Focus를 지정하고, AttackTarget·UseSkill·InteractTarget은 발령 시 대상 스냅샷을 받는다. C++ 정책이 Pet별 명령과 실행 권한을 결정하고, Controller 소유 StateTree Brain 하나가 행동을 실행한다. Character는 생존·전술·명령을, Combat은 공격·시전·쿨다운을 소유한다.

Guard는 제한 검색 실패 후 원래 지점을 유지한다. Free는 교전할 적이 없으면 배회한다. Stop 중 명시 적 스킬은 스킬 권한만 받아 접근·시전하고 정상 완료 시 Follow와 전투 허용을 적용한다. 더 최신 사용자 입력이 해당 완료 효과보다 우선한다. 시험 DA로 실행기를 증명한 뒤 운영 DA를 한 번에 하나씩 전환한다.

### 2. 저장소와 환경 기준선

| 근거 | 확인한 사실 | 남은 검증 |
|---|---|---|
| Git | `main@b5341ca`. 최종 검토 시작 시 두 계획 문서에 앞선 작업본 변경이 존재 | 후속 단계 착수 시 HEAD와 변경 상태 재확인 |
| 설치본·모듈 | `C:/Program Files/Epic Games/UE_5.8/Engine/Build/Build.version`은 5.8.4 CL 58902052. uproject EngineAssociation은 5.8이며 GameplayStateTree 활성화. Build.cs에 AIModule, NavigationSystem, EnhancedInput, StateTreeModule, ImGui 존재 | P03의 GameplayStateTreeModule 링크/UHT/UBT. 실행 중 에디터의 버전 문자열과 플러그인 상태는 P00에서 대조 |
| StateTree 설치 헤더 | GameplayStateTreeModule의 `Components/StateTreeAIComponent.h`, `StateTreeAIComponentSchema.h`, `StateTreeComponent.h`에 AI schema·Start/Stop·자동 시작·`SendStateTreeEvent`. StateTreeModule의 `StateTreeTaskBase.h`에 EnterState, ExitState, Tick, `bShouldStateChangeOnReselect`; `StateTreeTypes.h`에 OnEvent/OnStateCompleted | 새 에셋에서 전이 배치, 같은 Leaf 재선택, Instance Data, 종료 결과를 P03에서 증명 |
| 이동 설치 소스 | AIModule의 `AIController.cpp`는 `MoveTo` 안에서 AlreadyAtGoal/일부 실패 시 `RequestMoveWithImmediateFinish` 호출. `PathFollowingComponent.cpp`의 `OnPathFinished`가 `OnRequestFinished` 방송. Possess 자동 시작은 `bStartAILogicOnPossess`에 따름 | P04에서 반환 전후 완료·Abort 및 실제 Nav 유효성 검증 |
| Nav·EQS·입력 | `NavigationSystem.h`의 `ProjectPointToNavigation`·`GetRandomReachablePointInRadius`, AIModule `EnvQueryManager.h`, EnhancedInput의 `EnhancedInputComponent.h` 확인 | P04 샘플 선택·투영, P08 키 충돌·포커스. 실제 EQS 실행은 범위 밖 |
| 테스트 설치본 | Core `Misc/AutomationTest.h`, Developer/FunctionalTesting `FunctionalTest.h`와 Build.cs, `FunctionalTestingEditor`의 Editor 모듈 및 기본 비활성 기술자 확인 | P00에서 라이브 활성 상태, BP 생성 가능 여부·발견·실행, 에디터 모듈 필요성 확인. 빌드·실행은 NOT RUN |
| ue-mcp | 이전 개정의 `project/get_status`가 이 프로젝트 라이브 연결을 확인. Blueprint 부모·CDO 및 Asset Registry 저장 역참조를 읽음. 프로젝트 노출 목록에 statetree·pie·epic 제한 표시 | P00에서 현재 맵·그래프·기능 테스트를 승인된 editor 경로로 확인. 레지스트리는 미저장·런타임 참조를 포함하지 않음 |

| 에셋 | 확인 증거 | 후속 판독 |
|---|---|---|
| `/Game/Bluepinrts/BP_PetCompanionCharacter` | 부모 PetCompanionCharacter, PetBaseData None. 저장 참조는 AttckHitLevel, PetAITest_BP_CPP | 배치 인스턴스 오버라이드, 실제 초기화 경로 |
| `/Game/Bluepinrts/BP_PetCompanionCharacter2` | 같은 부모, PetBaseData는 DA_Pet_Test_01. BP_PlayerCharacter의 저장 참조와 PetLifecycleTests·PetHealthTests·PetDamageTests·PetItemStatTests·WeaponEffectTests의 로드 경로 확인 | 플레이어 Manager의 실제 템플릿 값과 스폰 시 DA 우선순위 |
| 두 Pet BP 및 `/Game/AI/Pet/BP_PetCompanionAIController` | 양쪽 CDO가 PlacedInWorldOrSpawned 및 해당 Controller BP를 사용. Controller 부모 PetCompanionAIController, BehaviorTreeAsset은 BT_Pet, bStartAILogicOnPossess는 False | 전환 시 BP 오버라이드와 실제 런타임 Brain 확인 |
| `/Game/AI/Pet/BT_Pet`, `/Game/AI/Pet/BB_Pet` | BT 역참조는 Controller BP, DA_Pet_Test_01·02. BB 역참조는 BT_Pet과 `/Game/Test/AI_BP_vs_CPP_Performance/BT_TestPet_Blueprint` | 활성 노드·BB 타입·서비스 주기·옵저버, 커스텀 이동 태스크 실사용 |
| `/Game/Data/DataTableRow/DT_Pet`, `/Game/Data/Pets/DA_Pet_Test_01`, `/Game/Data/Pets/DA_Pet_Test_02` | 패키지 존재. 기존 조사에서 DA_Skill_TestPowerShot·DA_Skill_TestHealingField 이름 확인 | DT 행별 참조, DA 실제 유효값과 스킬 override |
| `/Game/Maps/PetTest`, `/Game/Maps/PetAITest_BP_CPP`, `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, `/Game/EnhacedInput/IMC_UIInputMappingContext`, `/Game/UI/Main/WBP_PlayerHUDWidget` | 저장소 패키지 존재. PetTest는 기존 통합 관찰 환경 | 월드·Nav·입력·WBP 바인딩과 실제 포커스 모드 |

### 3. 현재 구현과 호출 흐름

아래 소스 경로는 `Source/BornToEndure/` 기준이다. 괄호 안 숫자는 기준 커밋의 진입 줄이다.

| 흐름 | 진입 → 책임자 → 결과 | 이행 시 보존할 점 |
|---|---|---|
| 생성 → AI | `Character/Player/PlayerCharacter.cpp` → `Component/PetManagerComponent.cpp` RequestSpawnAndAddPet(58) → DA·무기·Mesh·BT 비동기 준비 → CompletePendingPetSpawn(122)에서 월드·Owner·클래스·경로 재검사 → SpawnPreparedPet(150). 동기 SpawnAndAddPet도 같은 생성 함수에 합류 | 실제로 SpawnActor 후 TryInitializePet 호출. 실패하면 회수. GUID로 등록, OnDestroyed 연결, SetFollowOwner, TryStartPetAI 성공 후 OnPetAdded 방송. 동기 구독자가 제거할 수 있어 반환 전 재검사 |
| 초기화·소유 | `Character/Pet/PetCompanionCharacter.cpp` TryInitializePet(81)이 BT/BB·Mesh·무기를 요구하고 Stat·Item·Combat 연결, HP·스킬 초기화. `Character/Pet/PetCompanionAIController.cpp` OnPossess/SetPlayerTarget → OwnerActor 키 → TryStartPetAI → RunBehaviorTree | 먼저 Possess될 수 있다. Owner 늦게 공급, 준비 재호출, 태어날 때 HP 0도 지원. Free에서도 소유 Player는 생명주기·회복용으로 유지 |
| 입력 → 선택 | PlayerCharacter::SetupPlayerInputComponent에서 이동·기본 공격·상호작용·Pet 상세 입력 바인딩. DefaultPlayerController::SetUpPlayerInputMode가 IMC 추가. PetSelectionWidget의 OnPetSelected → PlayerHUDWidget::HandlePetSelected → 상세 갱신 | GetActivePet은 PetList[0]. ImGui의 SelectedPetId는 검사 화면용. 단축키 1–4 → 전투 선택 집합 → 개별 결과 반환 경로는 조사한 네이티브 코드에 없음. 상점·보상 수신자 선택 보존 |
| 탐지 → 접근 → 일반 공격 | `Component/EnemyDetectorComponent.cpp` UpdateEnemyList는 Player 중심 Enemy 오브젝트형 겹침 → 약참조 캐시. `AI/Pet/BTService_PetRadar.cpp` TickNode가 0.1초 C++ 기본 주기로 가장 가까운 준비된 적과 소유자 반경 내 접근점 갱신. `AI/Pet/BTTask_PetAttack.cpp`가 BB 표적 변경 시 Combat 표적 변경 → SetAttackTarget → StartAttack → 타이머 ExecuteAttack → 기존 무기·발사체·피해 문맥 | Radar 범위 판정은 사거리 +30cm, Combat::IsValidAttackTarget은 최종 AttackRange의 XY 거리. Clamp 결과가 실제 Nav 경로 또는 사격 가능 지점이라는 보장 없음. 별도 BTTask_MoveToAttackPosition 소스는 Tick마다 MoveTo 재요청, Idle을 성공 처리. 운영 BT에서 이 코드 실행 여부는 미확인 |
| 스킬 → 종료 | `AI/Pet/BTService_PetActiveSkill.cpp`이 복귀 키와 생존 확인 → `Component/PetCombatComponent.cpp` TryUseActiveSkill(449). 스킬·대상·효과 리소스와 공격 문맥 캡처, 쿨다운 시작, 일반 공격 정지. CastSeconds=0이면 같은 호출에서 완료, 그 외 타이머와 세대 사용 | CompleteActiveSkillCast(502)는 대상·월드 재검사 후 효과 또는 실패 처리. 완료 및 CancelActiveSkill(629)에서 StartAttack 경로 존재. Self 회복은 FollowPawn의 Manager에서 부상 아군을 찾고 일부 Self 효과는 적 후보도 요구. Manual도 기존 데이터 검증을 통과해야 함 |
| 피해 → Downed | Character::TakeDamage → Stat의 HP 차감 → HP≤0이면 EnterDowned(352). MaxHealth 변화와 생성 직후도 진입 가능. 생존 상태를 먼저 바꾸고 상태효과·시전·공격 해제, AI::StopForDowned, 이동 비활성화, OnPetLifeStateChanged | 소유·장비 보존. Heal은 Alive만 허용. 확인한 경로에 부활 없음. 적 AI는 별도 BaseEnemyAIController의 BT를 사용하며 ABaseEnemyCharacter가 활성 세대와 전투 준비 상태 소유 |
| 제거 → 정리 | Manager::RemovePet → 목록·델리게이트 정리 → Destroy 실패 시 복구. 외부 Destroy는 HandlePetDestroyed, 월드 종료는 Manager::EndPlay에서 대기 로드 취소. Character::EndPlay가 Stat 구독 해제·ShutdownCombat·UnPossess, Controller::OnUnPossess가 이동·Focus·Brain·BB 정리 | 이미 전달 중인 완료 이벤트·풀 반환은 Destroy만으로 검출 불가. `Data/CombatDamageEvent.cpp` FCombatTargetRef::Capture/IsCurrent는 Enemy 재활성 세대 검사. 일반 공격은 현재 약참조를 유지하다 BuildAttackInfo에서 재캡처하므로 이전 생명과 새 생명 구분 보강 필요 |
| 플레이어 상호작용 | `APlayerCharacter::Interact` → `UInteractionComponent::TestInteraction` → `PerformInteractionTrace` → `IInteractable::Interact(APlayerCharacter*, ADefaultPlayerController*)` 호출 | 플레이어·상점 경로는 보존. Pet 자격·취소·예약·완료를 표현하는 계약은 별도 검증 필요 |
| 장비·스탯·시너지 | PetItemComponent::TryAddItemInternal/TryRemoveItem → RebuildSynergyState → PetStatComponent::ApplyModifierBatch로 가역 스탯 적용. RefreshActiveSkillOverride → PetCombatComponent::RefreshActiveSkillLoad → PetActiveSkillAssetPreloader lease | Item이 장착과 시너지, Stat이 최종 범위·HP, Combat이 유효 스킬·lease를 소유. 신규 AI는 정의와 최종 스탯을 읽고 기존 거래에 관여하지 않음 |
| 투사체·풀 | Combat::BuildAttackInfo/SpawnWeapons → 무기 발사 → ObjectPoolSubsystem::RequestPoolActor/ReturnPoolActor. Enemy의 ActivateActor·DeactivateActor가 활성 세대를 갱신하고 피해 문맥은 FCombatTargetRef로 세대를 검사 | 이동/발사 권한은 이전 세대에서 즉시 회수. 이미 전달된 지속 효과와 발사체 사용권은 기존 수명으로 회수 |
| 관찰·테스트 | PetDebugComponent::DrawManagementTab/ApplyPendingAction은 현재 월드의 지연 조작. PetLifecycleTests는 BP_PetCompanionCharacter2와 BT 준비를 검사하며, PetActiveSkillTests는 현재 정의 검증 | ImGui는 공통 러너 호출과 결과 표시에 사용. 레거시 Automation을 유지하고 새 이동/시전·실행기 테스트는 해당 단계에서 추가 |

관련 증거는 [Manager](../../Source/BornToEndure/Component/PetManagerComponent.cpp), [Character](../../Source/BornToEndure/Character/Pet/PetCompanionCharacter.cpp), [AIController](../../Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp), [Radar](../../Source/BornToEndure/AI/Pet/BTService_PetRadar.cpp), [Combat](../../Source/BornToEndure/Component/PetCombatComponent.cpp), [기존 수명 테스트](../../Source/BornToEndure/Tests/PetLifecycleTests.cpp)에 있다. 별도 UPetManager는 단순 ActorComponent이고 PlayerCharacter가 생성하는 소유 관리자는 UPetManagerComponent다.

### 4. 요구사항 차이

| ID | 상태 | 관찰 → 필요한 변경 |
|---|---|---|
| R01 | 일부 구현 | PetList·GUID·상세 보기 → 고정 슬롯, 스냅샷 배분, 수신 결과 |
| R02 | 미확인 | BT에 Wait 이름 → 현재 위치 대기, Free 배회 실패 대기 |
| R03 | 일부 구현 | Owner 거리 키 → 실제 도착·복귀 히스테리시스와 직접 지시 교체 |
| R04 | 충돌 | Player 기준 Radar가 최근접 적을 덮어씀 → Pet 중심·세대 기반 유지·실사격점 |
| R05 | 일부 구현 | 시전 스냅샷·쿨다운 재사용 → 스킬 접근 권한·조건 재검증·최신 의도 |
| R06 | 일부 구현 | Character Downed·BT/전투 정리 → 새 Brain과 모든 의도·예약 정리 |
| R07–R10 | 일부 구현/누락 | Follow용 거리 동작만 확인 → Stop 권한, Free 배회, Guard 지점과 유한 검사 |
| R11–R12 | 누락 | Combat 조준 회전·일부 복귀 → 독립 Focus, 직접 공격, Reset·Recall |
| R13 | 누락 | 플레이어 전용 Interact 호출 → 검증용 Pet 상호작용 대상·예약·결과 |
| F01–F05 | 확장 전용 | 일부 기반 API 존재 → 이동 권한, 대상 자격, 후보 공급, 예약과 결과 사유 경계 |

### 5. 실행기 이행

StateTree 채택은 확정이다. 시험 DA만 새 실행기를 사용한다. 이전 DA는 직렬화 기본 BT와 기존 스폰 경로를 유지하며 새 명령은 `UnsupportedExecutor`로 반환한다. 동일 월드의 서로 다른 Pet에서 비교하고 같은 Pawn의 동시 실행을 금지한다. Enemy BT는 현행 유지한다.

### 6. 목표 구조와 데이터 소유권

~~~mermaid
flowchart LR
    PC[PlayerController Focus] -->|발령 시 스냅샷| PM[PetManagerComponent]
    PM -->|슬롯 GUID와 명령 순번| PET[PetCompanionCharacter]
    PET --> POLICY[PetCommandPolicy]
    POLICY -->|실행 의도| AI[PetCompanionAIController]
    AI -->|재평가 이벤트| ST[StateTree Leaf]
    ST -->|이동 요청| AI
    ST --> COMBAT[PetCombatComponent]
    ST --> TARGET[상호작용 대상]
    COMBAT -->|시전 결과| AI
    TARGET -->|실행 ID와 결과| AI
~~~

PlayerController의 Focus와 각 Pet의 대상을 독립 보관한다. Manager는 PetList, 고정 슬롯과 소유 세대, 배분 순번을 관리한다. Character는 LifeState, ControlMode, Tactic, Stop, AutoSkill과 Active/Pending/Resume을 보관한다. Policy는 값 입력에서 수락 결과와 효과를 산출한다. Controller는 현재 Pawn의 실행 기록과 요청 수명을 보관한다. Action State는 실제 Leaf와 실행 기록에서 파생한다. Combat은 무기·협의된 발사 권한, 시전·쿨다운·lease를 다룬다. DA는 실행기 선택과 조정값만 제공한다. 검증용 상호작용 대상은 자체 실행·결과·예약을 관리한다.

### 7. 명령과 실행 권한

[가이드 R01–R13 및 D01–D08](../Guides/PetAIReworkPlanning.md#5-final-functional-specification)을 정책 원본으로 적용한다.

1. 조준 입력을 검증해 Player Focus를 설정한다. 함께 공격하는 입력은 이번 지정에서 성공한 스냅샷만 사용한다. Attack·적 대상 스킬은 발령 시 한 번 캡처한 `FCombatTargetRef`를 전달한다. Self는 Combat의 자격 규칙을 사용한다. 상호작용 대상의 약참조·대상 수명 토큰은 전투 세대와 별개다.
2. Manager가 배분 전 한 번 순번과 수신자 GUID를 확정한다. 각 수신자에서 소유·월드·생명·Ready, 지시 자격·이동 권한, 순번을 검증한다. `Rejected`는 기존 지시를 보존한다. 방송 전 정책과 무효화 상태를 확정하고 다음 수신자를 다시 검증한다.
3. Character는 Active 하나, 보호 구간의 최신 Pending 하나, D08 전용 재개 기록 하나를 두는 것이 기본안이다. 설정은 필드별 최신 값과 Reset·Stop 등 순번 경계를 기록한다. 예전 전체 배분이 재진입한 새 지시를 덮어쓰면 안 된다. 이동 전 스킬은 Recall로 교체 가능하다. 실제 Casting은 최신 유효 명령을 보류하며, 순번 기준 교체는 원래 명령에 `Superseded`를 연결한다.
4. 완료는 동일 생명·실행 세대에서 한 번 기록한다. Downed·제거를 먼저 처리한다. 더 최신에 수락한 직접 지시나 Reset이 있으면 이전 적 시전의 기본 Follow·Stop 해제를 건너뛴다. 그 외에는 더 최신 전술·전투 허용 설정이 해당 완료 효과보다 각각 우선한다. 최신 유효 지시 적용 뒤 D08의 이전 공격을 재평가한다. 사망·풀 재사용·실패·취소는 이유가 있는 종결이며 새 명령을 재귀로 시작하지 않는다.
5. Controller는 명령 소유권을 일반 공격, 스킬 접근·발동, 상호작용, 반환과 배회에서 각각 검사한다. Stop이나 자격 상실 시 신규 실행을 회수한다. 이미 시작한 탄환·지속 효과는 기존 수명을 따른다.

**명령 종결과 실행 중단.** 수동 스킬이 직접 Attack을 중단하면 당시 작동하던 공격 실행만 회수한다. 원래 OrderSequence를 재개 후보로 보관하며 이 시점에 Superseded나 다른 종결 결과를 내지 않는다. 재개 시 같은 주문으로 새 ActionGeneration을 사용하고 Accepted를 다시 내지 않는다. 새 유효 직접 지시는 보관한 주문을 Superseded로, Stop·Reset·전술 변경·Downed·제거는 취소로, 대상 세대 소실은 Failed(TargetLost)로 종결한다. 먼저 종결된 건은 재개 불가이며 최종 결과는 한 번이다. 자율 공격은 명령 순번 없이 기존 표적 후보만 재평가한다. 스킬 실패 후에도 동등한 재검증을 거쳐 공격 재개를 허용하는 것은 D07의 설정 보존과 양립하는 DEFAULT다. 접근·시전의 실패는 스킬 주문을 별도로 종료한다.

### 8. StateTree·이동·비동기 실행

**실행 계층(제안).** Root → Alive → Autonomous 아래 Casting, Returning, Approaching, Attacking, Interacting, Roaming, Idle을 둔다. Interacting은 검증용 계약까지 사용한다. Mounted는 향후 별도 이동 권한으로 처리한다. Parent는 읽기와 공통 조건만 맡고 Leaf만 실행한다. Downed는 Character에서 즉시 중단한다.

**전환 계약(제안).** Controller가 권한·의도를 먼저 확정하고 `SendStateTreeEvent`로 재평가를 요청한다. Autonomous 공통 OnEvent 전이에서 활성 실행 키와 새 의도의 차이를 검사하고 같은 가지에서 상태를 다시 선택한다. 각 Leaf 진입 조건은 확정된 행동·소유권을 검사한다. 동일 키면 전환 없이 유지한다. 도달·완료·실패는 먼저 소유 실행 결과로 접수하고 다음 의도를 평가한다. 대기 중인 Task는 Running, 소유 작업이 검증되어 끝나면 Succeeded 또는 Failed를 한 번 반환한다. Leaf의 OnStateCompleted 전이는 재선택으로 연결하고 Idle을 유효한 기본 상태로 둔다. 실행 필수 바인딩이 불가하면 진단 후 실행을 중단한다. 이벤트와 완료 트리거가 겹치면 동일 결과를 중복 적용하지 않는다. Casting 중 재선택은 현재 시전 키를 유지한다. 전이 배치·Task 반환 및 재선택 방식은 P03 에셋 시험에서 검증하는 기본안이다.

**같은 Leaf의 변경.** 실행 키에는 행동, 명령 순번 또는 자율 소유자, 표적·생명 세대, 접근 목적, 목적지 revision을 포함한다. Approaching A→B, A 공격→A 스킬, 연속 Attacking 타깃 교체, Player→Guard 반환, Roam 새 점, 상호작용→적 전환에서 키 변경만 세대 증가·권한 교체를 유발한다. `bShouldStateChangeOnReselect`가 설치 헤더에 있음은 확인했다. 동일 활성 Leaf의 재진입·Exit 보장은 P03에서 시험하고, 보장이 부족하면 Controller의 단일 실행 기록에서 키 변경을 명시적으로 적용한다. Task Instance Data 또는 Controller 기록에 핸들을 보관한다. 공유 Task 정의와 비동기 콜백에 가변 런타임 데이터나 `FStateTreeExecutionContext&`를 남기지 않는다.

**환경 재평가.** Controller가 원본 변경을 감지하거나 통지받아 필요한 경우에만 실행 의도를 갱신한다. 탐지 검사는 Idle·Roaming에서 적 진입을 확인한다. Anchor의 이동·설정 변경과 전투 중 현재 위치/표적의 경계·사거리 변화를 제한된 주기로 확인한다. 기존 스탯 변경 통지와 유효 장비·스킬 교체를 활용하고, Combat의 쿨다운 만료는 계산된 만료 시각 또는 제한 검사로 알린다. 표적 종료·활성 세대, 경로 종료·무효, 복귀·배회 재시도는 통지나 제한된 재검사로 처리한다. 대기·복귀·탐지의 실행 권한을 확인한 뒤 이벤트를 모으며 동일한 실행 키는 유지한다. 구체 주기·통지 방식은 P03–P06의 실제 동작과 비용을 기준으로 결정한다.

| 이동 목적 | 실제 완료 조건 |
|---|---|
| NormalAttack | 표적 세대, XY 공격 사거리, 무기별 시야와 경계 권한 |
| ActiveSkill | 요청한 스킬·표적 세대, 실제 CastRangeCm·시야·상태 조건 |
| Interaction | 유효 대상·예약, 상호작용 거리·위치와 승인 |
| Return | Anchor revision, 완료 반경 및 유효한 도착 경로 |
| Roam | 도달 가능한 지정점과 수락 반경, 권한 유지 |

**이동 요청.** 의도 확정 → ActionGeneration 예약 → 옛 ID·권한 분리 → Abort → 현재 세대용 완료 수신 준비 → MoveTo → 반환 코드와 ID 확정 → 조기 통지 대조 → 도착 조건 재검증 → 원래 명령 결과 확정 순으로 처리한다. 반환 전 기록한 콜백은 반환한 ID와 일치할 때만 사용한다. AlreadyAtGoal과 즉시 실패는 통지와 반환을 한 결과로 합친다. 진행 요청은 PossessGeneration·ActionGeneration·FAIRequestID·GoalRevision을 확인한다. 부분 경로·Abort는 실제 도착 성공을 뜻하지 않는다. ExitState는 자기가 열었던 핸들과 요청만 정리한다. 회복·경계·스킬·상호작용이 같은 이동 소유자를 사용한다.

**수명과 엔진 연결.** Controller 소유 AI 컴포넌트를 강참조한다. StateTree 컴포넌트 자동 실행과 Controller Possess 자동 실행을 모두 끄고, 선택된 에셋·AI Schema와 현재 Pawn 컨텍스트를 검증한다. 기존 Brain을 정리한 다음 연결하고 Ready·Alive·Owner를 확인하여 StartLogic한다. 동일 세대 중복 시작은 무시한다. Downed·Owner 상실·UnPossess·EndPlay는 외부 비동기 권한부터 무효화하고 Pawn Context 해제 전 정리한다. Pet GUID·소유 세대, 적 ActivationGeneration, 스킬 ActiveSkillCastGeneration, 미래 EQS QueryID와 상호작용 실행 ID를 각각 검증한다. 외부 대상은 약참조, 소유 리소스는 반영 참조 또는 기존 lease를 사용한다.

### 9. 전투·스킬·직접 탐색

- 일반 공격의 P05 실행 경로를 P07 직접 AttackTarget에서 재사용한다. 자동 공격과 직접 공격의 권한만 분리한다. AttackTarget 시 동일 세대의 표적을 계속 유지한다. 새 발사 차단과 이미 발사된 투사체의 결과를 각각 검사한다.
- Guard 공격점은 저비용 반경 겹침 → 현재 위치 → 제한 후보 → 투영 후 실 사거리·시야·높이·완전 경로로 판정한다. Geometric proof는 Combat의 XY 사거리와 일치할 때만 `ProvenOutside`다. 검색 예산 소진은 `SearchExhausted`, Nav 비가용은 `NavUnavailable`이다. 어느 실패도 Guard를 해제하지 않는다. 외부에서 내부로 복귀하는 경로와 일반 Guard 전투의 내부 경로를 구분한다.
- P06 접근 시 현재 Combat 스킬을 재사용하되 CastRangeCm 기준 접근과 시전 개시를 분리한다. 현재 Enemy 자격 검사는 3D 거리 기준이며 독립 LOS 게이트는 관찰하지 못했다. 무기 시야 규칙의 적용 가능 범위를 P06에서 검증하고 스킬용 조건으로 구분한다. 스킬 ID만으로 동일 자산이라 가정하지 않으며 요청의 유효 정의·교체 세대를 재검증한다. OwnerPlayer 및 효과 유형별 지원은 ValidateDefinition과 효과 분기 기준으로 한정한다.
- 검증용 상호작용 대상은 접근점·범위·Pet 자격·예약·실행 ID·결과·취소 여부만 노출한다. 플레이어 구매/상호작용 인터페이스는 유지한다. 외부에 부작용이 시작되면 대상의 취소 및 결과 계약을 따르며 취소 후 늦은 결과는 Pet의 새 의도에 적용하지 않는다.

**Guard 위치 공급과 실패 공유.** P04의 공통 투영·경계·경로 검증을 사용해 P05에서 일반 공격 위치와 Guard 자율 후보를 공급한다. P07은 같은 계산에 직접 명령당 한 배치와 종료 계약을 적용한다. 자율과 직접 공격은 표적 생명 세대·Anchor/사거리 등 관련 조건을 기준으로 실패 기록을 공유한다. ProvenOutside는 관련 위치·사거리 변화까지 배제하거나 싼 검사만 한다. SearchExhausted·Unreachable은 유예 후 재시도한다. NavUnavailable은 Nav 준비 또는 제한 재검사에서 평가한다. TargetLost는 예전 세대를 폐기한다. 유효한 새 직접 명령에는 별도 한 배치를 허용한다.

**취소 불가 상호작용.** 접근 및 취소 가능한 작업은 새 유효 지시로 교체한다. 이미 시작한 취소 불가 작업은 대상이 확인하는 종료까지 보호하고 최신 유효 직접 명령 하나를 보류한다. Downed·제거는 Pet 권한·콜백만 즉시 무효화한다. 대상은 기존 실행 ID로 외부 효과와 예약을 확정·정리하며, 실제 종료 또는 안전 취소 확인 전 예약을 양도하지 않는다. 이후 신호는 새 Pet 실행에 적용하지 않는다. 검증 대상에서 양쪽 경로를 증명하고 실제 콘텐츠별 추가 정책은 보류한다.

### 10. 탐지·배회와 성능

Pet 중심 ObjectType Overlap을 재사용하고 낮은 비용의 조건을 먼저 적용한다. 탐지 위상을 슬롯별 분산하고 중복 후보 제거·기존 대상 유지·실패 대상 재시도 유예를 적용한다. Stop·직접 탐색에서 불필요한 탐지를 억제한다. Free는 `GetRandomReachablePointInRadius`로 후보를 받고 최소 이동량·Nav agent·월드 적합성을 검사한다. 검색 반경·최소 거리·재시도 간격·최대 시도·탐지 주기는 기존 설정과 중복을 제거한 뒤 DA에 둔다. 배회 한 묶음의 실패 횟수를 제한하고 Idle로 대기한다. 유예 만료, 관련 Nav·장애물 변화, 새 적·후보 중 실제 감지 가능한 계기에서 갱신한다. Stop·전술 변경·직접 지시·Downed는 배회 요청과 재시도를 무효화한다.

성능은 두 묶음으로 기록한다. 동등 기능 비교에서는 1/4마리 BT/ST의 맵·웨이브·시드·장비와 탐색 주기·후보 수/활성 적·이동·스킬 조건을 맞춘다. 정렬할 수 없는 차이와 측정 구간을 기록하여 실행기 비용 해석을 제한한다. 신규 기능 부하는 Free 배회·Guard·직접 스킬·네 Pet 혼합 입력에서 따로 측정한다. Overlap 수·고유 후보·공격점 후보·Nav 투영·경로 질의·MoveTo·Leaf 전환·동일 Leaf 재시작·타깃 변경·프레임 시간을 분리해 기록한다. 실측 전 수치나 성능 향상을 확정하지 않는다.

### 11. 호환성과 확장

DT 행 및 기존 장비·스탯·시너지·상태이상·공격·시전·보상·상점 계약을 보존한다. 운영 DA는 한 건씩 전환하고 원래 BT 참조의 롤백 지점을 둔다. 참조 검사에는 두 Pet BP, AIController CDO, 성능 시험 BP/BT/BB와 소스 테스트까지 포함한다. 별도 승인으로만 레거시를 제거한다.

Mounted는 Player movement권·사거리 내 정지 행동·Recall 거부까지만 계약한다. EQS는 검증된 위치 후보 공급 계약의 교체점이다. 실제 장치 공격과 자율 상호작용, 예약 확장, 탐색 위치 기억·평가, 실패 반응은 승인된 후속 콘텐츠 범위에서 적용한다.

**시험 격리 기본안.** 현재 Game/Editor 타깃과 uproject의 유일한 프로젝트 모듈은 BornToEndure이며 Pet·Debug 핵심 클래스는 `BORNTOENDURE_API`로 선언되어 있다. Proposed Editor 시험 모듈은 반영 테스트 타입과 Functional 어댑터를 소유하며 Runtime을 참조한다. P03에서 실제 사용 멤버의 export와 로딩/언로드를 검증한다. P07의 Runtime 상호작용은 최소 자격·시작·결과 계약에 의존하고 검증 Actor는 이를 구현한다. P08 ImGui는 World에 유효한 공통 실행 콜백을 조회하는 기본안이며, 등록·해제·World 종료를 검증한다. Editor 타깃의 Development와 Game 타깃의 Development를 구분하여 Runtime 역참조를 확인한다. 동등한 분리와 검증을 제공하는 더 단순한 구조도 선택 가능하다. P09에서 운영 DA/ST의 재귀 참조, 실제 Cook 결과와 Shipping 빌드로 격리를 확인한다.

### 12. 설계 리뷰 및 미확인 항목

| Severity | Section | 문제 | 근거 | 해결 및 검증 단계 |
|---|---|---|---|---|
| High | §7/R11 | 기존 Focus가 공격과 복귀 취소까지 소유 | 기존 계획과 Combat SetFocus의 조준 역할 | P01–P02 객체 분리·스냅샷, P07–P08 실제 공격과 입력 |
| High | §9/R10 | 기존 Guard 실패가 Follow와 표식 제거를 유발 | 이전 문서의 조건부 전환 및 T07b/I02 기대 결과 | 유한 검사 및 Guard 보존, P07 검증 |
| High | §7–§9/R05 | 기존 종료의 StartAttack 자동 재개가 명령 권한을 건너뜀 | CompleteActiveSkillCast·CancelActiveSkill | P05 발사 게이트, P06 종료에 최신 정책과 재개 심사 적용 |
| High | §8 | MoveTo 완료가 반환 전에 도착할 수 있음 | 설치 엔진 ImmediateFinish 호출 | P04 조기 큐·반환 ID 합류와 Abort 검증 |
| Medium | §8 | 이벤트 전이 및 동일 Leaf 재진입은 시험 에셋 검증 전 | 설치 헤더에서 API 확인, 새 ST 미작성 | P03 시험 상태에서 전환·갱신 및 네 Pet 격리 확인 |
| Medium | §9/R13 | 기존 플레이어 인터페이스로 Pet 전달과 취소·예약을 보장할 수 없음 | IInteractable::Interact의 인자·void 반환 | P07 Test Double/검증용 Actor에 최소 계약 |
| Medium | P00/P08/P09 | Functional Test 활성·발견, Cleanup·Cook 분리 실증 전 | 설치 모듈과 연결만 확인 | P00 도구/발견, P08 격리·정리 실패, P09 Shipping·Cook |

확정 게임플레이는 가이드 D01–D08을 따른다. 미확정 값은 키 바인딩, 후보·재시도 예산과 테스트 환경 구성이다. P00 기준선과 각 책임 단계의 실측으로 결정한다.

## Part II. 단계별 실행 계획

표에 Source·Config로 시작하는 항목은 저장소 루트 기준이다. 나머지 C++ 경로는 `Source/BornToEndure/` 기준이다. Target.cs는 Source 루트 기준이다. `.h/.cpp`는 같은 디렉터리의 두 파일, `/Game`은 콘텐츠 루트다. 기존 파일에 제안하는 새 심볼과 모든 신규 파일·에셋을 Proposed로 표시한다. 각 단계는 앞 단계 결과와 해당 단계의 표를 입력으로 사용한다.

**공통 검증 절차.** 후속 세션에서 에디터 종료 후 UHT/UBT, 에디터에서 지정 테스트와 에셋 컴파일, 필요 시 실제 NavMesh가 있는 월드에서 Functional/PIE를 차례로 확인한다. 다음은 설치 경로와 타깃·기존 테스트 이름을 확인한 **실행 후보**다. 이 문서 작성 중에는 빌드·게임 테스트를 실행하지 않았다.

```powershell
$engineRoot = 'C:/Program Files/Epic Games/UE_5.8/Engine'
$projectFile = 'E:/Unreal Projects/BornToEndure/BornToEndure.uproject'
& "$engineRoot/Build/BatchFiles/Build.bat" BornToEndureEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
& "$engineRoot/Binaries/Win64/UnrealEditor-Cmd.exe" $projectFile -unattended -nop4 -nosplash '-ExecCmds=Automation RunTests BornToEndure.Pet.P01.Lifecycle' '-TestExit=Automation Test Queue Empty' -log
```

각 실행에서 빌드 종료 코드, 테스트 발견 수, 개별 이름·성공/실패, assertion/error, 종료 원인과 로그 경로를 대조한다. 필터가 0건이거나 타임아웃이면 통과로 기록할 수 없다. 자동 테스트는 격리된 GameInstance/World·AI·필요한 Nav와 장비를 준비하고, 생성한 Actor·위임·타이머·월드·풀 사용권을 성공/실패 모두에서 회수한다. 비동기 검사는 조건/이벤트 + 명시한 시간 제한으로 결정한다. 시간 제한은 시나리오 데이터에 두고 실패 시 Pet GUID·요청 ID·활성 leaf·마지막 사유를 남긴다. 순수 정책은 값 데이터, World Automation은 독립 World가 기본이다. Functional과 ImGui는 사전 상태와 Cleanup을 검증한 Fixture에서 World를 재사용할 수 있다. 풀·웨이브·Subsystem 상태를 복원할 수 없으면 별도 World나 레벨을 사용한다. Cleanup 실패 시 다음 실행을 차단한다.

#### P00 — 기준선과 시험 환경 확보

**Status:** COMPLETE · 사용자 PIE 관찰 반영 및 P00 종료

**목표**　현재 BT 기반 Pet의 자산 설정과 실행 결과를 재현 가능한 기준선으로 남긴다. P01은 명령 정책의 초기 조건과 기존 실패 판정을, P03은 시험 월드와 Functional 실행 환경의 확인 결과를 사용한다.

**착수 조건**　브랜치·HEAD·기존 변경을 기록한다. UBT 직전 프로젝트 에디터의 PIE 및 미저장 패키지를 확인하고 정상 종료를 확인한다. 각 PIE 시나리오는 `PetTest`에서 새 세션으로 시작하고 종료 후 맵과 미저장 상태를 대조한다.

| 순서 | 절차 | 증거 |
|---|---|---|
| 저장 자산 감사 | `DT_Pet` 두 행 → DA → BT/BB → 노드와 키를 추적한다. 두 Pet BP, Player의 Manager와 Controller BP를 대조한다. 배치 오버라이드, 스킬 및 IMC를 확인한다. | 저장 참조·CDO·배치값·PIE 유효값을 구분한다. 성능 비교 BP/BT 소비처도 기록한다. |
| T00a · UBT/Automation | 종료한 에디터에서 본 문서의 `BornToEndureEditor Win64 Development` 빌드를 실행한다. `UnrealEditor-Cmd.exe`의 필터에 `BornToEndure.Pet`을 사용하고 실패한 테스트는 정확한 이름으로 각각 재실행한다. | 빌드·프로세스 종료 코드, 발견·완료 수, 테스트별 결과, 실패 assertion과 로그. `P01.Lifecycle`, `P04.Health`, `ActiveSkill.Definition`은 필수 확인 항목이다. |
| T00b · PIE | `PetTest`에서 실제 Player·Pet·Enemy·Nav와 입력을 확인하고 BT Debugger/Blackboard에서 아래 시나리오를 관찰한다. | 실제 BP/DA·장비, 조작 가능 Pet 수, 활성 적 수, 거리·지형, 입력 모드, 조작과 런타임 결과. P09 성능 비교에는 조건이 일치하는 실측값을 사용한다. |
| T00c · Functional | 라이브 플러그인 상태와 `AFunctionalTest` 부모 후보를 확인한다. 기존 파생 BP·배치 인스턴스와 `Project.Functional Tests` 발견을 확인한다. 발견된 경우 기존 테스트 한 건을 실행한다. | 클래스 선택, 발견, 실행을 별도로 기록한다. 실행 후보가 0건이면 P03 격리 맵으로 이관한다. 플러그인·에디터 모듈 필요성은 실제 차단 지점에서 재검증한다. |

| T00b 시나리오 | 조작과 기록 |
|---|---|
| 시작·Owner 공급 | 플레이어 스폰 Pet과 배치 Pet을 대조한다. 실제 DA·Controller·`OwnerActor`·Brain의 시작 상태를 기록한다. 지연 공급은 기존 `Lifecycle` 테스트로 별도 확인한다. |
| 표적 교체·경계 왕복 | 적 A 교전 중 더 가까운 적 B를 투입하고, 소유자 경계·벽·Nav 단절 구간을 왕복한다. BB 표적·접근점, 실제 발사·이동·복귀를 기록한다. |
| 시전 중 복귀 | 양의 `CastSeconds`를 가진 유효 스킬 시전 중 복귀 조건을 만든다. 완료·취소·효과 적용·기본 공격 재개를 기록한다. |
| Downed·제거 | 시험 맵의 기존 조작으로 재현 가능한 경로를 관찰한다. 중단과 풀 회수는 `Health`·`Lifecycle` assertion 증거를 별도로 연결한다. |

**판정과 후속 단계**　기존 BT 기준선은 사용자 PIE 확인과 종료 결정으로 확정했다. 시전 중 복귀와 Downed·제거는 개별 PIE 관찰값 없이 P00 점검을 종료했다. 기존 무기·상태효과 실패 2건은 P05–P06 및 P09 회귀에서 기준선과 대조한다. Functional 발견·실행 검증은 P03 격리 맵에서 이어간다.

**범위**　기존 동작의 감사와 시험 및 이 문서의 기록. 기존 결함 수정, 시험 에셋 생성, 플러그인 또는 설정 변경, 밸런스 수정은 각 책임 단계에서 다룬다.

**Progress Record**　P00 완료. UBT 성공 · Automation 22/24 통과 및 실패 2건 단독 재현 · T00b 사용자 PIE 확인 · T00c P03 이관.

| 항목 | 실행 결과와 잔여 확인 |
|---|---|
| 기준선 | 2026-12-06 KST · `feat/pet-ai-system@b5341cafd032d0d06fedb0d22a070300246d0dfd` · UE 5.8.4 CL 58902052. 브랜치 생성 전부터 이 문서와 계획 가이드에 변경이 있었다. |
| 저장 자산 | `Pet_01 → DA_Pet_Test_01` · `Pet_02 → DA_Pet_Test_02`. 두 DA와 Controller BP가 `BT_Pet`을 참조하고, `BT_Pet`과 비교용 `BT_TestPet_Blueprint`가 `BB_Pet`을 참조한다. 두 Pet BP의 Controller CDO는 `BP_PetCompanionAIController`. `BP_PlayerCharacter`의 `PetManagerComp.DefaultPetClass`는 `BP_PetCompanionCharacter2`. |
| BT·BB·입력 | 트리 루트 Selector에 `BTService_PetRadar`와 `BTService_PetActiveSkill`이 연결돼 있다. Radar 저장값은 0.1초 간격, 편차 0초, Owner 제한 1,000cm. 그래프의 복귀와 공격 접근은 엔진 `BTTask_MoveTo`를 사용하며 공격 Sequence에는 Pet Attack, 마지막 분기에는 Wait가 있다. BB 키는 Object `SelfActor`·`OwnerActor`·`TargetEnemy`, Bool `bIsTooFar`·`bInAttackRangeKey`, Vector `MoveTargetLocation`이다. Player IMC 10개 매핑에서 숫자 1–4는 발견되지 않았고 UI IMC는 0개였다. 런타임 입력 포커스는 미확인이다. |
| DA 기본 스킬 | 두 DA의 시작 무기는 `Weapon_Fire_01`. PowerShot은 Enemy 대상, 1,000cm, 시전 0.4초, 쿨다운 5초. HealingField는 Self 대상, CastRange 0cm, 시전 0.4초, 쿨다운 12초. 장비 적용 후 유효 스킬은 PIE에서 미확인이다. |
| T00a · UBT | 종료 코드 0. 타깃 최신 상태, 작업 0건. `BornToEndure`의 `StateTreeModule` 사용에 대해 `.uproject`의 `StateTree` 직접 의존성 경고가 출력됐다. 명령행 에디터 부팅 로그에는 Enemy/Item/Weapon DataTable 행 멤버 초기화 오류가 별도로 출력됐다. |
| T00a · Automation | 24건 발견·실행, 22 통과·2 실패. `P01.Lifecycle`, `P04.Health`, `ActiveSkill.Definition` 모두 통과. 실패는 `P07.FireBurningMigration`과 `P07.OperatingWeaponStatusMigration`. 두 필터 모두 단독 실행에서 1건 발견·실패를 재현했다. 프로세스는 각 실행에서 0으로 종료했으므로 로그의 개별 결과를 판정 기준으로 삼았다. |
| 실패 영향 | `FireBurningMigration`은 `WeaponEffectTests.cpp:781`의 화상 피해 누계 단언에서 첫 기대값 9에 실제값 100. `OperatingWeaponStatusMigration`은 `WeaponEffectTests.cpp:1213`의 발사 스냅샷 적중 효과 수 단언 실패. P01 필수 세 테스트에는 동일 실패가 나타나지 않았다. P05–P06 전투·스킬 검증과 P09 운영 회귀에서 두 실패를 기준선과 대조한다. |
| T00b · 초기 PIE 기록 | 직접 시작한 `PetTest`에서는 Player 1, Pet/Controller 0, NavMeshBoundsVolume 1. 시작 위치 `(0, -600, 100.15)`cm는 `(0, -600, 10.00)`cm로 Nav 투영됐다. `MainLobby` PIE에서 `PetButton → StartButton`으로 정상 진입하니 `PetTest`에 `BP_PetCompanionCharacter2` 1마리와 Controller 1개가 등록됐다. 유효 DA는 `DA_Pet_Test_01`, BB는 `BB_Pet`, `OwnerActor`는 실제 Player, Brain의 `IsRunning`은 `true`였다. `TargetEnemy`는 `None`, `bIsTooFar`는 `false`였다. Enemy 인스턴스 32개는 두 경로 모두 `Z=-10000cm`에 있었다. PIE를 종료하고 에디터를 원래 `PetTest`로 복귀했다. |
| T00b · 스폰 (사용자 PIE) | `MainLobby`에서 선택한 Pet 데이터로 `PetTest`에 Pet이 스폰됐고 AI가 동작했다. |
| T00b · 소유자와 BT (사용자 PIE) | 런타임 Blackboard에서 `OwnerActor`가 Player였고 BT가 실행 중이었다. |
| T00b · 입력 (사용자 PIE) | 플레이어 이동과 UI 선택이 모두 가능했다. |
| T00b · 추적과 공격 (사용자 PIE) | 적이 스폰되면 Pet이 따라가 자신이 장착한 무기로 공격했다. |
| T00b · 표적 교체 (사용자 PIE) | Blackboard의 `TargetEnemy`가 가까운 적으로 바뀌었고 Pet이 해당 적을 공격했다. |
| T00b · 힐링장판 (사용자 PIE) | 아군 또는 Pet 자신이 피해를 입어 발동 조건을 충족하면 힐링장판 스킬이 동작했다. |
| T00b · 전투 중 복귀 (사용자 PIE) | 교전 중 플레이어와 거리가 멀어지자 Pet이 즉시 플레이어를 따라왔다. |
| T00b · 벽과 거리 판정 (사용자 PIE) | 플레이어와 Pet 사이에 벽이 있어도 둘이 원형 범위 안에 있으면 Pet이 따로 이동하지 않았다. |
| T00c · Functional 이관 | 설치 헤더에서 `AFunctionalTest`의 Blueprint 상속 선언을 확인했다. 현재 `FunctionalTestingEditor` 비활성, `/Game` 파생 BP 0, `PetTest` 배치 인스턴스 0, 명령행 필터 `Project.Functional Tests` 일치 0건. 클래스 선택기의 실제 후보 및 정상 발견·실행은 P03 격리 맵에서 검증한다. 이번 P00에서 모듈 필요성을 확정하지 않았다. |

**로그**　`Saved/Logs/P00-Pet-Automation-20261206-120152.log` · `P00-Fire-20261206-120308.log` · `P00-Status-20261206-120344.log` · `P00-Functional-20261206-120419.log`. UBT 로그는 `%LOCALAPPDATA%/UnrealBuildTool/Log.txt`에 생성되며 후속 도구 호출에서 덮어쓸 수 있다.

#### P01 — 명령의 수락·보류·교체 계약

**Status:** COMPLETE · 명령 정책 구현 및 Automation 검증 완료

**Objective**　월드 없이 명령 충돌과 완료 사유를 판정한다.

**Requirements**　R03, R05–R13, D01–D08, F01·F02, H03–H05, H07

**Prerequisites**　P00 기준선 기록 및 문서 D01–D08. 월드·StateTree·실제 이동/스킬/상호작용은 필요 조건에서 제외한다.

**Current Implementation**　생존·HP·시전은 이미 구현되어 있다. 현재 전투 UI 선택이나 BB에는 독립적인 전술/직접 명령 계약이 없다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| 추가 | AI/Pet/PetCommandPolicy.h | FPetCommand, FPetCommandState, FPetCommandDecision | 명령·상태·사건 및 판정 결과의 값 타입 선언 | 실행·대기·재개할 주문의 수명 표현 |
| 추가 | AI/Pet/PetCommandPolicy.cpp | ReducePetCommand | 현재 상태·사건·검증된 환경을 받아 다음 상태, 주문별 결과, 실행·회수 권한 반환 | 월드 없이 수락·교체·완료 순서 판정 |
| 추가 | Tests/PetCommandPolicyTests.cpp | BornToEndure.Pet.CommandPolicy | T01a–T01e 및 T01m에서 상태와 주문별 결과 검사 | 명령 충돌·세대 격리·이동 권한 검증 |

**Implementation Details**

- 입력은 Pet 상태·소유 검증 결과, UTC가 아닌 주입된 월드/시험 시계의 만료 값, 시전·이동 가능 여부 및 순번이다. 정책은 수신 결과와 후속 상태/효과만 계산한다. Character 연결과 실제 배분은 P02에서 한다.
- 직접 주문은 Active 하나, 보호 중 Pending 하나, D08 Resume 하나로 제한한다. 조건이 유효한 최신 직접 명령이 Pending을 교체한다. 재전송은 GUID·순번으로 중복 효과를 막는다.
- Reset·Stop·전술·새 주문의 순번 장벽과 필드별 마지막 유효 설정을 함께 추적한다. 완료 처리 시 D01–D08 조건을 검사하고, 이전 완료 정책이 더 최신 설정을 덮어쓰지 않게 한다. 실패·취소는 종결 이유만 기록하고 전술 효과를 발행하지 않는다.
- 가짜 완료·실패·중단·세대 바뀜·재진입 사건을 입력으로 생성해 가이드의 충돌표를 전부 시험한다. Mounted에서는 이동이 필요한 Attack/Skill 및 Recall을 거부하고, 지원되는 정지 행동만 평가한다.
- 일대일 사용자 결과는 수락/보류와 종결을 구분한다. 만료된 요청은 한 번 종료하며 오래된 완료는 그다음 의도나 이전 공격 재개에 관여하지 않는다.

**Editor and Asset Tasks**　가이드 D01–D08을 가짜 실행 입력과 기대값의 기준으로 사용한다. 에셋 작업 없음.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T01a | R05 R07 R11 R12 H03 | 시전 중 연속 지시 | Alive·Casting, Follow | Guard→Stop→Attack A→Recall→UseSkill 두 건→시전 완료 | Guard·Stop은 최신 설정 유지. 최종 유효 UseSkill만 실행 후보이며 교체된 직접 지시는 각각 Superseded | Automation |
| T01b | R06 R07 R12 H03 | Reset과 입력 순서 | AutoSkill 꺼짐·Guard·활성 공격·Stop | 양쪽 순서로 Reset/Attack, Stop/Attack 평가. Downed 인가 후 다시 발령 | Reset 이후 지시만 살아 있고 AutoSkill 유지. Stop 뒤 공격만 직접 허용. Downed는 모두 거부 | Automation |
| T01c | R01 R11–R13 H03 | 잘못된 payload와 만료 | 유효 대기 1건·가짜 시계 | NaN 위치·소실 표적·중복 순번·기한 경과 입력 | 무효 요청은 기존 유효 의도 보존, 만료·중복 결과 구분 | Automation |
| T01m | F01 R06 | 미래 탑승 권한 계약 | Player 이동 권한, 실제 탑승 미사용 | 사거리 내/외 Attack 및 UseSkill, Recall, Downed 평가 | 이동 필요 요청·Recall은 MovementOwnedByPlayer. AI MoveTo 효과 0. 정지 실행은 자격에 따라 허용. Downed는 모두 거부 | Automation |
| T01d | R05 R07 R13 D01–D08 H03 H05 | 완료 정책과 재개 수명 | 가짜 결과·가짜 시계 | D01–D08 매개변수화. Attack #100→Skill #101 성공/실패·최신 지시·Reset·대상 소실·Downed 입력 | 중단 때 #100 종결 0, 재개 때 같은 순번·새 세대, 종료된 주문의 재개 0, 각 주문 최종 결과 1회 | Automation |
| T01e | R03 R05 R06 R11–R13 H03 | 직접 명령과 재진입 | 가짜 Active/Pending 및 결과 통지 중 신규 순번 | Attack↔Interact, Recall↔Attack, 접근→Recall, Casting→Recall, 늦은 이전 입력, Downed/제거 | 신규 유효 의도만 적용. 보호 중 시전 종료 전 교체 실행 0. 무효 새 입력은 기존 의도 보존 | Automation |

**Acceptance Criteria**　가이드 충돌표와 D01–D08에서 최종 전술·Stop·재개·권한 결과를 값 단언으로 검증함. 유효한 최신 주문만 실행 후보가 되고 중복 결과와 Downed 이후 동작 효과가 0건.

**Build and Validation**　공통 UBT + 신규 정책 테스트. 예외 조합은 파라미터별 결과를 보고.

**Compatibility and Risks**　기존 gameplay 진입점에는 연결하지 않는다. 정책 변경은 이후 사용자 조작 의미를 바꾼다.

**Rollback Boundary**　새 정책·테스트 파일만 회수 가능.

**Non-Goals**　키 바인딩·탐색·StateTree 에셋.

**Progress Record**　2026-12-06 KST · UE 5.8.4 `BornToEndureEditor Win64 Development` 빌드 성공. 정책과 테스트 소스 컴파일 및 Editor 모듈 링크를 확인했다. UBT 로그는 `%LOCALAPPDATA%/UnrealBuildTool/Log.txt`이며 후속 빌드에서 덮어쓸 수 있다.

`BornToEndure.Pet.CommandPolicy` Automation은 6건 발견·6건 실행·6건 통과했다(T01a, T01b, T01c, T01d, T01e, T01m). 개별 결과는 `Saved/Logs/P01-PetCommandPolicy-Verification.log`에 기록돼 있다. P01에서 전체 Pet 회귀와 PIE는 미실행이었다. 고정 슬롯과 수신자 연결은 P02에서 완료했다.

#### P02 — 고정 슬롯과 단체 배분

**Status:** COMPLETE · 고정 슬롯·대상 스냅샷·명령 배분 구현 및 Automation 검증 완료

**Objective**　최대 네 Pet에 안정 슬롯을 할당하고 유효한 수신자만 명령 처리한다.

**Requirements**　R01, R06, R11–R13, H03, H07

**Prerequisites**　P01. 최대 네 마리 규칙과 최초 선택 방식 확정.

**Current Implementation**　전투 명령 슬롯 1–4는 PetList의 배열 인덱스와 별개다. 최초 적격 Pet을 자동 선택하며, 선택한 Pet이 제거되면 새 선택을 할 때까지 빈 선택을 유지한다. 현재 게임 Pet은 기존 BT로 동작하고 새 명령에는 UnsupportedExecutor를 반환한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetManagerComponent.h/.cpp | ReservePetSlot, ReleasePetSlot, SpawnAndAddPet, RequestSpawnAndAddPet, CompletePendingPetSpawn, SpawnPreparedPet, RemovePet, HandlePetDestroyed, EndPlay | 예약·등록·회수를 기존 스폰과 제거 경로에 연결 | 비동기 중복과 슬롯 밀림 방지 |
| Modify | Component/PetManagerComponent.h/.cpp | SelectPetSlot, SelectAllPetSlots, DispatchSelected, FPetCommandDispatchResult | 슬롯·GUID별 명령 배분과 수신 결과 반환 | 부분 성공 및 동기 재진입 처리 |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp | TryInitializePet, CommandState, SupportsPetCommands, ReceivePetCommand, OnPetCommandResults, EnterDowned, EndPlay | Pet별 정책 상태 확정 및 Downed·제거 시 미종결 주문 정리 | 이전 상태로 재진입하는 문제 방지 |
| Modify | AI/Pet/PetCommandPolicy.h | EPetCommandReason::UnsupportedExecutor | 기존 BT 수신자의 미지원 사유 추가 | Gone·Downed·NotReady와 구분 |
| Modify | Core/DefaultPlayerController.h/.cpp | FPetCommandFocus, SetFocusTarget, ClearFocusTarget, CaptureFocusTarget | Actor 약참조와 적 활성 세대를 발령용 값으로 제공 | Player Focus와 Pet별 의도 분리 |
| Add | Tests/PetCommandDispatchTests.cpp | T02a–T02e, FPetCommandDispatchTestAccess | 실제 Manager와 Character 경로의 슬롯·배분·Focus 및 기존 조회 검증 | 로드 속도에 의존하지 않는 역순 완료 및 동기 재진입 재현 |

**Implementation Details**

- 동기·비동기 스폰은 가장 낮은 빈 슬롯을 먼저 예약한다. 준비 완료 시 OnPetAdded 방송 전에 GUID를 확정한다. 실패나 종료 시 일치하는 예약만 회수하며, Destroy 실패 시 원래 목록 위치·슬롯·선택을 복구한다.
- DispatchSelected는 발령 순간 점유 슬롯과 GUID를 캡처하고 순번을 한 번 발행한다. 각 호출 직전 슬롯·GUID·월드와 FollowPawn을 확인한다. ReceivePetCommand는 플레이어 Manager의 보유 목록, 생존·준비와 실행기 지원을 확인한다. UE의 Possess는 Actor Owner를 AIController로 설정하므로 소유 판정에는 Manager 보유 목록과 FollowPawn을 사용한다.
- 정책 상태와 수신 결과를 먼저 확정한 뒤 OnPetCommandResults를 방송한다. 통지 중 더 최신 Reset이나 Attack이 발령되면 이전 배분의 나머지 호출은 최신 순번을 덮어쓰지 않는다. 대체 Pet에는 이전 GUID로 발령된 명령을 전달하지 않는다.
- DefaultPlayerController는 Actor 약참조와 적의 FCombatTargetRef 세대를 저장한다. Focus를 바꾸거나 해제해도 이미 발령된 명령의 스냅샷은 유지된다. 결합 조작은 이번 Focus 설정의 성공 결과를 사용한다. 실제 입력은 P08에서 연결하고, Pet 상호작용의 자격·실행은 P07에서 검증한다.
- 역순 완료와 부분 성공은 WITH_DEV_AUTOMATION_TESTS에서만 제공하는 Manager·Character 시험 접근으로 검증했다. 게임 BT의 미지원 반환은 실제 BT Pet에서 검증했다.

**Editor and Asset Tasks**　기존 선택 위젯·레벨업/상점 선택 계약 유지. 새 IMC는 P08에서 연결.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T02a | R01 | 슬롯 안정·경합 | 동시 비동기 4건, 추가 동기 1건 | 역순 완료·2번 실패→빈자리 재요청→제거/재등록 | 5번째는 Full, 1·3·4 번호 불변, 다른 GUID로 낡은 명령 0건 | World Automation |
| T02b | R01 R06 H03 | 부분 성공·재진입 | 4개 수신자, 1 Downed, 통지 중 다른 1개 제거 | 개별/전체 동일 입력 호출, 제거 실패도 모의 | 결과는 슬롯/GUID별, 나머지 정상 처리, 실패 삭제 시 같은 슬롯 복구 | Automation |
| T02c | R01 M02 | 호환 조회 | 기존 BT Pet과 상세·상점 수신자 | 목록/첫 Pet 조회, 명령 발령, 제거 | 기존 조회·Added/Removed 횟수 유지, 미지원 별도 반환 | World Automation |
| T02d | R11 H03 H07 | Focus 독립성 및 실패 | 적 A/B, 정책 수신 기록만 있는 두 Pet | A만 지정, A 공격 발령, B 지정 후 B 스킬 발령, 결합 입력 실패, A 풀 재활성 | 지정만으로 실행 요청 0. Pet별 Payload 독립. 실패한 결합 입력에서 옛 B 사용 0. A 이전 생명 무효 | World Automation |
| T02e | R01 R12 H03 | 배분 중 동기 재진입 | 네 Pet. 첫 응답 Delegate가 더 최신 전체 Reset/Attack 발령 | 이전 배분의 나머지 슬롯 처리를 재개하고 수신 로그 검증 | 같은 GUID의 최신 상태가 보존되고 옛 요청이 다시 시작되지 않음 | Automation/World Automation |

**Acceptance Criteria**　점유+예약 ≤4, 중복 GUID 0개, 모든 수신자에 일치하는 결과 1건. 기존 소유·인벤토리 회귀 통과.

**Build and Validation**　UHT/UBT, 신규 배분 테스트, P01.Lifecycle/P02.ItemTransaction 재실행.

**Compatibility and Risks**　기존 디버그 대량 소환도 4마리 상한을 받는다. 실험용 추가 소환이 필요한지 P00에서 확인.

**Rollback Boundary**　슬롯 예약과 명령 수신만 제거. 기존 PetList, 행 ID·소유 Actor 보존.

**Non-Goals**　전투 AI 교체, 멀티플레이 RPC 추가.

**Progress Record**　2026-12-06 KST · UE 5.8.4 CL 58902052에서 BornToEndureEditor Win64 Development의 UHT/UBT 및 모듈 링크를 확인했다. 최종 빌드와 Automation 프로세스 종료 코드는 0이었다. 로그에서 13건 발견·실행·통과를 대조했다.

| 검증 | 결과 |
| --- | --- |
| T02a | 네 비동기 예약의 완료 함수에 4→3→2→1 순서로 결과를 전달했다. 다섯 번째 요청은 거절됐다. 2번 준비 실패 후 실제 비동기 재요청은 2번을 채웠고, 1·3·4번의 GUID와 번호는 유지됐다. |
| T02b–T02c | 부분 성공, Destroy 실패 복구, Downed·제거 종결, 통지 중 제거·재등록과 기존 BT의 UnsupportedExecutor 반환을 확인했다. 기존 첫 Pet 조회와 Added/Removed 통지도 검증했다. |
| T02d–T02e | 적 A 공격과 적 B 스킬의 스냅샷이 분리됐다. 실패한 결합 입력은 발령하지 않았고 적 A의 이전 활성 세대는 무효였다. 배분 중 더 최신 Reset이나 Attack을 발령했을 때 이전 발령은 최신 상태를 덮어쓰지 않았다. |
| 정책·수명·아이템 회귀 | Pet.CommandPolicy 6건, P01.Lifecycle 1건, P02.ItemTransaction 1건이 모두 통과했다. |

첫 실행에서 소유 판정이 Pet의 Actor Owner를 플레이어로 가정해 T02b–T02e가 실패했다. Manager 소유 목록과 FollowPawn을 기준으로 수정한 뒤 같은 검증 범위에서 13건이 통과했다. 기존 StateTree 직접 의존성 경고와 Enemy·Item·Weapon DataTable 행 초기화 오류는 계속 출력됐다. PIE, 전체 Pet 회귀, Shipping/Cook은 미실행이다.

**로그**　`C:/Users/Public/Documents/ESTsoft/CreatorTemp/`의 `BornToEndure-P02-UBT.log` 및 `BornToEndure-P02-Automation-Retry.log`. 첫 실행의 실패는 같은 위치의 `BornToEndure-P02-Automation.log`에 기록됐다.

**다음 작업 — P03 변경 계획**　시험 DA의 단일 StateTree Brain, 동일 Leaf에서 의도 교체, Functional 시험 발견·실행을 검증할 파일과 에셋을 구체화한다. 기존 BT Pet과 성능 시험의 참조를 확인한 뒤 AGENTS.md에 따라 변경 승인을 받는다.

#### P03 — 시험 Pet의 단일 StateTree 실행기와 전환

**Status:** COMPLETE · 단일 StateTree Brain·전환·동일 Leaf 키 교체·T03b 격리 월드 및 실제 PIE 검증 완료

**Objective**　시험 DA에서 활성 Brain의 단일성, 행동 전환, 같은 Leaf의 의도 변경과 수명을 증명한다.

**Requirements**　R02, R06, F01, H01–H02, H07–H08, M01–M03, M05

**Prerequisites**　P02 완료를 확인했다. 착수 전 시험 DA·격리 맵과 기존 BT 참조 목록을 확인한다. 현재 작업 트리의 FunctionalTestingEditor 활성화 상태를 대조하고 실제 Functional 시험 발견·실행을 검증한다.

**Current Implementation**　Manager와 Character에 슬롯별 수신 경로가 연결돼 있다. 현재 게임에서는 기존 BT가 실행되고 새 명령은 UnsupportedExecutor로 반환한다. Manager 선로딩과 Character 검증은 BehaviorTree/BB를 요구하며, AIController::RunBehaviorTree와 기존 수명 테스트도 BT/BB를 전제로 한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | BornToEndure.Build.cs | PrivateDependencyModuleNames | `GameplayStateTreeModule` 추가, 공개 헤더에는 전방 선언 유지 | 설치 엔진 AI 컴포넌트 링크 |
| Modify | Data/PetBaseDataAsset.h | EPetAIExecutorType, AIExecutorType, StateTree, UsesStateTreeExecutor, GetSelectedAIAssetPath | 기존 직렬화 기본 `BehaviorTree` 유지, 명시 선택 시 `StateTree` 사용 | DA 단위 롤백 |
| Modify | Component/PetManagerComponent.cpp | RequestSpawnAndAddPet, CompletePendingPetSpawn | 동기·비동기 선로딩과 재검증에서 선택 실행기 자산 1종만 요구 | ST DA가 BT 누락으로 거절되는 문제 방지 |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp | TryInitializePet, SupportsPetCommands, UsesStateTreeExecutor, GetStateTree, GetCommandState, ReceivePetCommand | ST 실행기 초기화·명령 지원 활성화 및 정책 확정 후 Controller 재평가 통지 | BT 호환 유지 및 ST 정책 연결 |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp | StateTreeAIComp, PossessGeneration, DesiredExecutionKey, ActiveExecutionKey, TryStartPetAI, SetPlayerTarget, SetAndRunBehaviorTree, StopForDowned, OnPossess, OnUnPossess, EndPlay, NotifyCommandStateChanged | Controller 소유 `UStateTreeAIComponent` 단일 Brain 연결, 자동 시작 비활성화, 세대·실행 키 관리 및 ST Pet의 BT 강제 실행 거부 | 실행기 중복 방지 및 수명 보장 |
| Add | AI/Pet/PetStateTreeTasks.h/.cpp | EPetAIAction, EPetAIApproachPurpose, FPetAIExecutionKey, GetPetAIReevaluateEventTag, FPetSTCondition_PetAlive, FPetSTCondition_ExecutionKeyChanged, FPetSTCondition_DesiredAction, FPetSTTask_Idle | 공통 실행 키 계약, 읽기 전용 조건 및 운영 호환 Idle Leaf 구현 | 운영 트리에서 재사용 |
| Add | Source/BornToEndurePetAITests/BornToEndurePetAITests.Build.cs, BornToEndurePetAITestsModule.cpp | FBornToEndurePetAITestsModule | Editor 전용 시험 모듈 의존(`FunctionalTesting`, `StateTreeEditorModule`, `PropertyBindingUtils` 등) 및 수명 등록 | Runtime·Game 타깃 격리 |
| Modify | BornToEndure.uproject, Source/BornToEndureEditor.Target.cs | BornToEndurePetAITests | Editor 전용 시험 모듈 등록(`BornToEndure.Target.cs` 미변경) | Game·Shipping 경계 확보 |
| Add | Source/BornToEndurePetAITests/StateTreeTransitionProbeTask.h/.cpp | FPetSTTask_TransitionProbe, FPetSTProbeTaskInstanceData, FPetSTProbeRegistry | 조기 완료·실패·동일 Leaf 실행 키 교체를 시험 에셋에서만 주입·관찰 | Runtime 및 운영 DA/ST 참조 차단 |
| Add | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp | APetCommandsFunctionalTest, FPetAIWorldScenarioRunner, FPetAITestAssetBuilder | `AFunctionalTest` BP 어댑터, 공통 월드 시나리오 러너(PIE·Editor World 격리 폴백) 및 시험 에셋 빌더 구현 | 테스트 반영 타입의 Shipping 미포함 |
| Add | Source/BornToEndurePetAITests/PetStateTreeExecutionTests.cpp | SetupAssets, T03a, T03c, T03d, T03e, T03f | BT/ST 공존, 선로딩 실패, Brain 소유권, 동일 Leaf 교체 및 4마리 Instance Data 격리 검증 | 후속 전투 없이 전환 계약 증명 |
| Modify | Tests/PetLifecycleTests.cpp | FPetLifecycleTest | 기존 BT 사례 유지, 저장된 `DA_Pet_AI_Pilot` 단일 ST Brain 생성·제거 검증 추가 | 이중 실행 검출 |
| Add | /Game/Tests/PetAI/ST_PetTransitionProbe, /Game/Data/Pets/DA_Pet_AI_Pilot, /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands | AI Schema·Probe ST·시험 DA·Functional Test BP·격리 레벨 | 공식 UE 5.8 Editor API(`FStateTreeCompiler`, `FKismetEditorUtilities`, `UPackage::SavePackage`)로 생성·컴파일·저장 | P03 검증 및 P04 이후 월드 시험 진입점 |

**Implementation Details**

- 엔진 `AAIController`는 Brain을 검색하고 `RunBehaviorTree`는 BTComp를 `BrainComponent`로 채택한다. 기존 BT Pet은 기존 실행 경로를 유지하며 ST 컴포넌트 생성은 시험 Pet의 ST 경로에서만 수행한다. 시험 Pet은 Controller 소유의 `UStateTreeAIComponent`를 사용한다. 기존 Brain이 있으면 먼저 정지하고 정리한 뒤 새 실행기를 연결한다.
- `UStateTreeAIComponent` 생성 시 자동 실행을 비활성화한 뒤 등록한다. StateTree 에셋과 AI Schema의 컨텍스트 및 Controller 호환성을 검증하고 `AAIController::BrainComponent`가 이 컴포넌트를 가리키는지 확인한다. Ready·Alive이고 Owner가 유효할 때만 `StartLogic()`을 호출한다.
- ST 선택 시 BB OwnerActor 요구를 제거하고 FollowPawn은 Character 원본에서 읽는다. 동일 Pawn·Possess 세대·StateTree 에셋의 재시작 요청은 중복 실행하지 않는다. ST Pet에서 `SetAndRunBehaviorTree`를 거부한다. Ready인 Downed Pet은 등록 상태를 유지하고 실행하지 않는다.
- Owner 상실과 UnPossess 시 이동 요청 및 비동기 세대를 먼저 무효화한 뒤 실행을 정지하고 이전 Pawn의 실행 데이터와 구독을 정리한다. Controller 재사용 시 새 Pawn 기준으로 초기화한다. EndPlay에서 실행기를 정지하고 Controller 소유 컴포넌트 및 Delegate를 정리한다.
- AI Schema의 AIController → `GetPawn()` → 현재 Pet → 읽기 전용 정책 결과 순으로 바인딩한다. Parent State는 공통 조건과 읽기 전용 데이터만 제공한다. 이동·공격·시전은 각각 상호 배타적인 Leaf에서만 실행한다. Idle도 Leaf에서 처리하며, 유효 명령이나 경계 변화가 없으면 이동·공격 호출은 0회다. 미구현 명령은 Unsupported로 반환한다.
- 각 Leaf의 진입 조건은 다음 행동과 수명 세대를 검사한다. 각 Task의 `ExitState`는 자신이 생성한 요청과 Delegate만 정리한다. 동일 Leaf 재선택 시 불필요한 요청 재시작 여부를 에디터에서 확인한다.
- 이동·시전 완료와 명령 적용을 Controller에서 모아 `SendStateTreeEvent()`로 행동 재평가를 알린다. 명령과 전술 데이터는 Character 원본에서 읽는다.
- World Automation은 격리 월드에서 러너를 직접 생성하고, FunctionalTest BP는 StartTest에서 호출하며, P08 ImGui는 PetTest에서 시작할 수 있으며 격리가 필요한 실행은 승인된 시험 월드로 연결한다. 실행 ID로 중복 시작을 거부하고 완료·실패·Timeout에서 자신이 만든 Pet·적·핸들을 정리한다. 월드 종료 시 새 행동을 막고 정리한다. Proposed 에디터 전용 모듈은 반영된 시험 타입과 BP 어댑터를 소유한다. ImGui는 P08에서 개발용 등록 경로로 공통 러너를 호출하며 운영 Runtime의 역방향 링크를 만들지 않는다. 시험 BP와 레벨은 /Game/Tests/PetAI 아래에 두고 운영 에셋에서 참조하지 않는다.

- §8의 명령·환경 이벤트와 완료/실패 전환을 Probe에서 검증한다. 시험 전용 Task를 사용하는 경우 시험 타입/모듈에 배치하고 Probe 외 에셋의 참조를 금지한다. 다음 선택·Idle 복귀·실행 횟수·취소 식별자를 관찰한다.
- 같은 Leaf의 키 비교와 실행 갱신 경로를 시험한다. 공유 ST를 쓰는 네 Pawn의 Instance Data, 실행 키, 요청 토큰이 독립인지 검증한다. Bridge의 StateTree 도구가 제한되면 승인된 Editor UI로 노드·Condition·Transition을 설정한다.
- `bStartAILogicOnPossess`와 컴포넌트 자동 시작을 각각 확인한다. Brain 연결·정리는 Pawn Context가 유효한 시점에 수행한다. 시험 전용 Leaf 또는 Task는 Probe와 검증용 DA에서만 참조한다. P04 이후 Runtime 호환 실행 트리는 공통 Task와 실제 행동을 사용한다. 운영 DA를 전환하기 전 테스트 경로·Editor 클래스의 직접 및 전이 참조 0건을 검증한다.

**Editor and Asset Tasks**　UHT/UBT 후 에디터 재시작, StateTreeAIComponentSchema로 Root/Alive/Autonomous/Idle 생성, Context의 AIController→현재 Pet 검증. 시험 DA는 기존 검증된 Mesh·무기·스킬 참조를 복사한다. UI 메뉴명·MCP StateTree 편집 지원은 Unverified. 수동 편집 후 Compile/Save/재로드.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T03a | M02 | BT/ST 공존 | 한 월드에 기존 DA와 시험 DA | 준비 전/Owner 공급/재호출/UnPossess→재소유 | Pet별 실행 Brain 0→1, 재호출 중복 0, 구세대 이벤트 무효 | World Automation |
| T03b | R02 R06 | Idle·Downed | 시험 Pet, 명령·적 없음 / 초기 HP 0 | 현재 위치 관찰→피해→명령→제거 | 살아 있으면 Idle·변위 허용오차 이내, Downed는 경로·공격·구독 0 | Functional |
| T03c | M02 | 선로딩 실패 | BT 누락 구형 DA, ST 누락 신형 DA | 동기/비동기로 각각 생성 | 선택 자산 누락 시 등록/Added 0, 예약·무기 lease 회수 | World Automation |
| T03d | M02 H08 | Brain 소유권 및 수명 | StateTree 시험 Pet, 기존 BT Pet, 동일 AIController 클래스 | ST 생성→Register→Possess→Start→Stop→UnPossess→재소유→EndPlay | GetBrainComponent가 ST 컴포넌트를 반환. 동일 Controller에 활성 Brain 중복 0. BT/ST 동시 실행 0. 이전 세대 이벤트 영향 0 | World Automation |
| T03e | H01 H02 H07 M01 | 이벤트와 동일 Leaf | Probe 및 상태/환경 이벤트 대역 | 의도 전환, 환경 이벤트 중복·동일 키, 목적 변경, 성공·실패 주입 | 같은 키 재시작 0, 변경 실행은 1회 교체. 실제 탐지·Nav는 P04–P05에서 별도 검증 | World Automation |
| T03f | H02 M02 M03 | 네 Pet Instance Data | 공유 ST, 독립 토큰 네 개 | 두 Pawn만 키 교체, 다른 한 Pawn UnPossess 후 이전 이벤트 발행 | 실행 키와 요청 정리가 소유 Pawn에만 적용되고 새 소유 세대 오염 0 | World Automation |

**Acceptance Criteria**

- 시험 Pet에서 `GetBrainComponent()`가 Controller 소유 `UStateTreeAIComponent`를 반환한다. 한 AIController의 활성 Brain은 최대 하나이며, 동일 Pawn의 BT/ST 동시 실행은 0회다.
- StateTree 정지 및 재소유 후 이전 Pawn의 이동·Delegate·이벤트로 새 행동이 실행되거나 종료되는 사례가 0회다.
- Parent와 Leaf의 중복 행동 실행이 0회다. 기존 BT Owner 테스트와 새 ST 시험이 모두 통과한다.

**Build and Validation**　GameplayStateTreeModule 링크·UHT/UBT, AI Schema·StateTree 저장·재로드, 기존 P01.Lifecycle 및 T03a–T03f. Editor Development와 Game Development에서 시험 타입 포함 범위와 모듈 의존 방향을 비교한다. Functional Test의 발견과 실행 결과는 따로 기록한다.

**Compatibility and Risks**　컨트롤러 재생성·자동 시작·BP 기본값이 실행을 앞당길 수 있음. 직렬화된 기존 DA를 일괄 저장하지 않는다.

**Rollback Boundary**　시험 DA/ST와 시험 에셋 참조를 먼저 해제하고 신규 실행기와 에디터 시험 모듈 등록·타깃 의존을 함께 회수한다. 기존 BT 경로로 복귀해 수명 기준선을 재검증한다.

**Non-Goals**　이 단계에서 전체 Pet를 ST로 변환하거나 공격/이동 구현.

**Progress Record**　2026-12-06 KST · UE 5.8에서 `BornToEndure Win64 Development`(Game 타깃, 종료 코드 0)와 `BornToEndureEditor Win64 Development`(Editor 타깃, 종료 코드 0)의 UHT/UBT 빌드 및 링크를 모두 확인했다. `BornToEndure.target`에는 `BornToEndurePetAITests`가 미포함이고 `BornToEndureEditor.target`에만 포함돼 단방향 모듈 격리를 확인했다.

공식 UE 5.8 Editor API(`UStateTreeEditorData` + `FStateTreeCompiler`, `FKismetEditorUtilities`, `UPackage::SavePackage`)로 `/Game/Tests/PetAI/ST_PetTransitionProbe`, `/Game/Data/Pets/DA_Pet_AI_Pilot`, `/Game/Tests/PetAI/BP_FT_PetCommands`, `/Game/Tests/PetAI/L_PetCommands` 4종을 생성·컴파일·저장했다(`Saved/Logs/P03-SetupAssets.log`). 이후 새 프로세스에서 저장 에셋을 재로드하여 아래 검증을 완료했다.

| 검증 | 결과 |
| --- | --- |
| T03a · T03c · T03d | 동일 월드 BT/ST 공존, 지연 Owner 공급·재호출 중복 0, BT/ST 누락 동기·비동기 실패 시 등록·Added·풀 lease 0 및 4슬롯 회수, `GetBrainComponent()` 단일 `UStateTreeAIComponent` 반환 및 `SetAndRunBehaviorTree` 거부·UnPossess/EndPlay 정리를 확인했다. |
| T03e · T03f | `ST_PetTransitionProbe`에서 `Idle → ProbeA`, 동일 키 중복 이벤트 3회 재시작 0, 동일 Leaf(`ProbeA`) 실행 키 교체 1회(이전 토큰 취소·새 토큰 발급), `ProbeB` 전환, `Succeeded`/`Failed` 완료 후 `Idle` 복귀를 확인했다. 공유 ST를 쓰는 4마리 중 2마리 키 교체·1마리 UnPossess/재소유 후 구세대 이벤트 차단과 타 Pawn 무오염을 확인했다. |
| T03b · Functional 발견/실행 | `Project.Functional Tests` 필터로 `Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b` 1건 발견·실행·통과를 확인했다(Idle 변위 허용오차 이내·경로/공격 0, Downed 정지·명령 거부, 초기 HP 0 등록 유지·미실행, 제거 정리). |
| 회귀(13건) | `BornToEndure.Pet.CommandPolicy` 6건, `CommandDispatch` 5건, `P01.Lifecycle`(기존 BT + 저장 `DA_Pet_AI_Pilot` 재로드 포함) 1건, `P02.ItemTransaction` 1건이 모두 통과했다. |

초기 실행에서 `T03c`의 비동기 대기 방식과 `TickWorld`의 `GFrameCounter` 미증가, Editor 전용 모듈의 `AFunctionalTest`가 Editor World에서 실행돼 `GameInstance`가 없던 문제를 각각 `ADD_LATENT_AUTOMATION_COMMAND`, `++GFrameCounter`, `FPetAIWorldScenarioRunner` 격리 월드 폴백으로 수정한 뒤 18건 Automation + 1건 Functional 전체 통과를 확인했다.

**로그**　`Saved/Logs/P03-SetupAssets.log` · `Saved/Logs/P03-Automation-Retry.log` · `Saved/Logs/P03-Functional-Retry.log` (초기 실패 기록: `Saved/Logs/P03-Automation.log`, `Saved/Logs/P03-Functional.log`).

**실제 PIE 후속 수정 및 검증 · 2026-12-06 KST**

- 초기 PIE에서 `ftest start`는 시험을 시작했으나 시작 무기 장착에 실패했다. `FPetAIWorldScenarioRunner`는 Alive Pet과 초기 HP 0 Pet 모두 기존 `UPetManagerComponent::RequestSpawnAndAddPet()`을 사용해 시작 무기 리소스가 준비된 뒤 등록하도록 수정했다. Idle 관찰은 Alive Pet 등록 완료부터 시작한다.
- `/Game/Tests/PetAI/L_PetCommands`의 PIE에 Editor 시험 모듈이 `Pet AI 시험` ImGui 창을 표시한다. `시험 실행` 버튼은 `ftest start`와 같은 `FT_PetCommands_T03b`를 실행한다. 무기 준비부터 정리까지 현재 단계와 경과 시간, 최종 결과 및 실패 사유를 표시한다. 기존 입력 전환 단축키는 `Alt+Q`다.
- 수정 후 UE 5.8.4 Editor·Game Development 빌드는 종료 코드 0이었다. Editor 타깃에 포함된 `BornToEndurePetAITests`는 Game 타깃에서 제외됨을 빌드 결과의 타깃 정보로 확인했다. Automation 18건과 격리 월드 Functional 1건이 모두 통과했다. 에셋 생성용 `P03.SetupAssets`는 회귀 실행에서 제외했다. [수정 후 회귀 로그](../../Saved/Logs/P03-Async-ImGui-Regression.log)
- 실제 PIE에서 `World=/Game/Tests/PetAI/UEDPIE_0_L_PetCommands`, `PIE=1`을 확인했다. 두 Pet 모두 `Weapon_Fire_01` 준비 후 `등록=1`이었다. `FT_PetCommands_T03b`는 Idle 변위, Downed 정지·명령 거부, 초기 HP 0 등록 및 AI 미실행, 제거 후 목록 정리를 통과했다. 수동 실행 결과는 PIE 로그로 확인했다. [PIE 로그](../../Saved/Logs/BornToEndure.log)

**미검증 항목 및 다음 작업**
1. **에디터 UI·에셋 육안 확인 (미실행)**: Unreal Editor에서 `/Game/Tests/PetAI/ST_PetTransitionProbe`의 `StateTreeAIComponentSchema`·노드·전이 구성, `/Game/Data/Pets/DA_Pet_AI_Pilot`의 `AIExecutorType = StateTree`와 운영 DA(`DA_Pet_Test_01`/`02`)의 `BehaviorTree` 기본값 유지, `/Game/Tests/PetAI/L_PetCommands`의 바닥·NavMesh·`FT_PetCommands_T03b` 배치를 육안 확인한다.
2. **전체 Pet 회귀 및 Shipping/Cook 격리 (후속 단계 이관)**: 전체 `BornToEndure.Pet` 스위트 재대조(P00 기준선 무기·화상 2건 실패 포함)는 P05–P06·P09에서, Shipping 빌드 및 Cook 패키지의 `BornToEndurePetAITests`·`/Game/Tests/PetAI/*` 미유입 검증은 P09(`T09d`/`I09`)에서 수행한다.
3. **P04 변경 계획 수립**: `/Game/Tests/PetAI/L_PetCommands`에서 실제 NavMesh와 시험 경로 조건을 확인한다. 공통 이동 요청 수명·조기 완료 대조·Anchor(Follow/Guard/Free/Recall) 및 Runtime 호환 공통 StateTree(`ST_PetCommand`) 변경 계획을 수립하고 AGENTS.md에 따라 승인을 받는다.

#### P04 — 공통 이동, Anchor 및 접근 계약

**Status:** COMPLETE · 공통 이동·Anchor·목적별 도착·배회 후보 공급자 및 T04a–T04f 전체 검증 완료

**Objective**　Follow·Guard·Free가 같은 위치 판정과 경로 수명 계약을 사용하게 한다.

**Requirements**　R02–R05, R07–R10, R12–R13, F01·F03, H02 H06 H07

**Prerequisites**　P03 단일 실행, NavMesh가 있는 격리 구역, 복귀 정책 승인.

**Current Implementation**　Radar는 Owner 거리 한계와 산술 클램프를 쓴다. 설치 엔진 MoveTo는 즉시 결과와 요청 ID, OnMoveCompleted는 개별 요청 결과를 제공한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Data/PetBaseDataAsset.h, Character/Pet/PetCompanionCharacter.h/.cpp | AI 설정과 Guard 위치 (Proposed) | 활동·복귀·재요청·오프셋 조정값과 지점 검증 결과 적용 | 경계 동작을 데이터로 조정 |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp (P03 Proposed), Character/Pet/PetCompanionAIController.h/.cpp | Returning, OnMoveCompleted, 이동 기록 (Proposed) | 소유 세대와 요청 ID가 맞는 이동만 종료 | 실패와 뒤늦은 성공 구분 |
| Add | Proposed /Game/AI/Pet/ST_PetCommand | Runtime 호환 공통 ST | Idle·Returning과 공통 이동을 연결하고 이후 단계에서 확장 | 전환 Probe와 운영 참조 분리 |
| Modify | /Game/Data/Pets/DA_Pet_AI_Pilot (P03 Proposed) | 공통 ST·Anchor 설정 | Pilot DA를 Runtime 호환 트리에 연결 | 실제 경계 왕복 확인 |
| Add | Proposed Tests/PetAINavigationTests.cpp | Anchor·경로 결과 (Proposed) | 투영 전후와 이동 상태를 각각 검사 | 경계 떨림 재현 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 복귀·경로 ID·경계 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (P03 Proposed) | ApproachPurpose, MoveRequestRecord, Candidate Provider (Proposed) | 공통 이동과 조기 완료 대조, 다섯 목적의 도착 콜백 및 배회 후보 공급 연결 | 후속 행동별 MoveTo·Abort 중복 방지 |

**Implementation Details**

- Follow는 이동 Player의 슬롯 오프셋으로, Guard는 고정 투영점으로 복귀한다. Free 자동 반환 없음. Recall만 임시 Player Anchor를 사용한다. Guard 지정은 Nav 투영·경로 검증 후 교체한다. 반경, 다른 층의 Nav 연결 및 유효 도착을 검사한다. 외부에서 들어가는 반환 경로의 권한과 Guard 내부 전투 이동을 구분한다.
- Controller 이동 실행 기록과 공통 종료 처리는 §8 순서를 따른다. Start 전 구독 및 발행 맥락을 만들고, 반환 전 완료는 임시 보관한다. 반환 ID가 나온 뒤 완료를 합쳐 한 번 반영한다. Abort와 낡은 ExitState는 새 요청이 확정되기 전에 옛 소유권을 무효화하여 새 요청을 정리할 수 없게 한다.
- NormalAttack, ActiveSkill, Interaction, Return, Roam의 도착 조건은 실행자에서 주입한 검사로 연결한다. 시험에서는 가짜 거리/시야/상호작용 조건으로 P05–P07 의존성을 제거한다.
- 기본 반경 관계는 `0 ≤ 완료 < 복귀 시작 ≤ 활동`이다. 투영한 슬롯 오프셋은 완료 반경 안에 두고, 못 찾으면 제한된 대체점 검사 후 실패로 처리한다. 활동 반경은 위치·경로의 외곽 상한이고 복귀 시작/완료는 상태 전환과 해제 기준이다. 자율 공격 후보는 검증 오차를 빼고 복귀 시작 경계 안에 공급하여 반환 직후 재이탈을 줄인다. Guard 직접 공격은 자체 유효 영역과 직접 지시 우선권을 적용한다. 이동 Anchor 및 Pet의 실제 위치는 유지 검사에서 다시 확인한다.
- 부분 경로는 도착 성공과 구분한다. 명시 Recall은 제한 재시도 소진 시 명령을 Failed로 종결한다. 자율 Returning은 유예 뒤 Idle에서도 경계 차단을 계속 적용한다. 완료 반경 재진입, Anchor·경로 조건 변화, 유예 만료로 재평가한다. 유효한 직접 지시는 그 행동의 이동·경계 권한으로 처리한다. 전술 변경은 새 Anchor로 재판정하고 Downed는 이동·유예를 정리한다.
- 배회 위치 공급은 Nav agent에 맞는 도달점·최소 거리·쿼리 상한을 검증한다. Roaming 전이는 P05에 연결한다.

**Editor and Asset Tasks**　시작·완료·활동 반경은 P00에서 읽은 기존 유효 거리로 시작해 시험 DA에 명시 저장. 4개 오프셋, 투영, 장애물, 경계 밖 다층 위치를 확인. 좌표 진실값은 Character, 게임 표식 연결은 P08.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T04a | R03 R09 | 대형·반경 히스테리시스 | 이동 Player와 슬롯 4개 | 시작 반경 바깥부터 완료 반경 안으로 이동, 투영과 Anchor 이동 검사 | 완료 전 왕복 전환 없음, 슬롯 목표는 완료 반경 안, 유지 중 불필요한 재요청 0 | Functional |
| T04b | R03 R07 R10 R12 | 복귀 정책과 Stop | 실제 Guard 이동, Free 정책 대역 | Free+Stop의 이동 허용 판정, Guard+Stop 외부 복귀 후 Recall | Free는 이동 권한 0. Guard 복귀 및 Recall 뒤 원래 Guard 유지. 실제 배회 중단은 T05e | Policy Automation/Functional |
| T04c | R03 F01 H06 | 복귀 실패·늦은 완료 | 단절 Nav, 신규 지시 및 부분 경로 | 명시 Recall과 자율 반환을 각각 실패시킨 뒤 Player 접근/경로 회복·낡은 완료를 주입 | Recall은 Failed 1회. 자율 대기 중 경계 밖 자율 전투 허가 0, 관련 조건 회복 시 재평가. 낡은 ID 무효 | World Automation/Functional |
| T04d | R03 R08 R10 | 반경과 오프셋 설정 | 시험 AI 설정 복제 | 0·NaN 주기, 역전 반경, Nav 투영 후 완료 반경 밖 오프셋 | 부적합 값 거부 또는 유효 대체점, 원래 Anchor 보존 | Automation |
| T04e | H02 H06 R03 | 조기 통지 대조와 실제 즉시 완료 | 가짜 실행기 및 실제 AAIController 격리 Fixture | 대역으로 반환 전후·동기 Abort 순서를 단언. 실제 MoveTo에서 AlreadyAtGoal 및 유효 실패/교체의 반환 코드와 통지 ID 대조 | 대역과 엔진 관찰을 분리 기록. 요청별 종결 1회, 이전 Abort/ExitState로 신규 ID 취소 0 | Automation/World Automation |
| T04f | R04 R05 R08 R10 R13 H07 | 목적별 검증과 반환 경로 | Nav 단절/외부 Guard Pet 및 가짜 도착 조건 | Guard 밖에서 안으로 복귀. 같은 점을 공격·스킬·상호작용 목적별로 평가. 배회 후보 상한 검사 | 복귀 허용·내부 전투 제한 구분, 목적별 도착 결과 차이와 제한된 Nav 질의 입증 | Functional/Automation |

**Acceptance Criteria**　도착 판정은 반경과 유효 경로를 모두 만족한다. 복귀 중 자율 탐색·신규 공격 0, 무효 Guard로 기존 Anchor 손실 0. 직접 공격으로 복귀가 실제 교체되는 검증은 P07에서 수행한다.

**Build and Validation**　UHT/UBT, 에셋 Compile/Save/재로드, T04와 재소유 회귀. 정밀도 허용치는 시험 DA·Nav agent 기준으로 기록.

**Compatibility and Risks**　Nav 투영은 경로 보장이 없다. stale 콜백 차단을 새 이동을 중단시키는 전역 StopMovement로 대체하면 회귀한다.

**Rollback Boundary**　시험 트리의 Returning 전이와 이동 요청부, DA 설정만 격리하여 P03 Idle 시험으로 복귀.

**Non-Goals**　실제 승마, EQS, HUD 표식, 순간이동 구제.

**Progress Record**

P04 is **COMPLETE**. The Pilot Data Asset uses `/Game/AI/Pet/ST_PetCommand`, and all P04 contracts (`T04a`–`T04f`) plus the shared `Pet AI 시험` ImGui runner passed. P05 remains unstarted.

| Check | Latest observed result |
|---|---|
| UE 5.8.4 Development builds | `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` passed. The Game target receipt excludes `BornToEndurePetAITests`. |
| Editor asset setup and readback | `BornToEndure.PetAI.P04.SetupAssets` passed. The runtime tree compiled and saved, the Pilot reference was read back in a fresh Editor session, and `FT_PetCommands_T04_Return` was added alongside the original test actor and two Nav volumes. The Asset Registry reported no direct dependency on the project test module or transition Probe. Shipping and Cook isolation remain P09 checks. |
| Targeted Automation and Functional regression | **21/21 passed** in `BornToEndure-P04-Recovery-Regression.log`, including `BornToEndure.PetAI.P04.PIE.Return`, `BornToEndure.PetAI.P04.T04d.ReturnSettings`, and the P03 `FT_PetCommands_T03b` Functional Test. |
| Actual P04 PIE | Map `/Game/Tests/PetAI/L_PetCommands`, runtime world `/Game/Tests/PetAI/UEDPIE_0_L_PetCommands`. Four Pets reached their assigned formation points after the Player moved. Guard+Stop returned from outside its anchor, and an invalid Guard point preserved the existing anchor. Recall completed once on success and returned one `PathFailed` result on failure. Free+Stop idled. |
| Movement lifetime and recovery | The immediate `AlreadyAtGoal` notification matched the returned move ID. An injected stale Abort did not cancel the active move. While the Player was off NavMesh, the Follow Pet waited without an active path or attack target. Returning the Player to reachable NavMesh triggered a successful retry without a new order. |

The Pilot controller owns one return move at a time and matches completion against its move ID, possession generation, and execution key. After the first four-Pet run timed out, the formation spacing was widened and the move was kept active through arrival-radius entry. The corrected run passed. UE-MCP was used for asset and map readback. A reflective Functional Testing call through the bridge caused an Editor assertion, so the successful PIE run used native Unreal Automation with the common scenario runner.

##### Next work for P04 (Completed — ready for P05)

All P04 automation and PIE Functional checks passed on 2026-12-07 KST:
- **Pure & isolated Automation (5/5 passed, `Saved/Logs/P04-UnitAndIsolated-Verification.log`)**: `BornToEndure.PetAI.P04.T04d.ReturnSettings`, `T04d.RoamSettings`, `T04e.MoveLifecycleDouble`, `T04e.LateExitState`, `T04f.ArrivalPredicates`.
- **Actual PIE Functional batch in `/Game/Tests/PetAI/UEDPIE_0_L_PetCommands` (5/5 passed, `Saved/Logs/BornToEndure.log`)**: `FT_PetCommands_T04_Boundary` (`T04a`), `FT_PetCommands_T04_Terrain` (`T04c`/`T04d` with `PetAI_P04Fixture_IslandA`/`IslandB`/`NarrowLedge`), `FT_PetCommands_T04_Roam` (`T04f`), `FT_PetCommands_T03b`, and `FT_PetCommands_T04_Return`.

###### P04 deferred test TODO

- [x] **T04a — Repeated boundary transitions.** Passed in PIE (`FT_PetCommands_T04_Boundary`, `Saved/Logs/BornToEndure.log`).
- [x] **T04c — Disconnected NavMesh and partial paths.** Passed in PIE with user-placed `PetAI_P04Fixture_IslandA` and `PetAI_P04Fixture_IslandB` (`FT_PetCommands_T04_Terrain`, `Saved/Logs/BornToEndure.log`).
- [x] **T04d — Projected offset outside the arrival radius.** `ReturnSettings` and `RoamSettings` passed in Automation (`Saved/Logs/P04-UnitAndIsolated-Verification.log`); narrow-ledge fallback and Guard anchor preservation passed in PIE (`FT_PetCommands_T04_Terrain`).
- [x] **T04e — Synchronous replacement and late ExitState.** Passed in `BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble` and `T04e.LateExitState` (`Saved/Logs/P04-UnitAndIsolated-Verification.log`).
- [x] **T04f — Purpose-specific arrival and roam limits.** Passed in `BornToEndure.PetAI.P04.T04f.ArrivalPredicates` (`Saved/Logs/P04-UnitAndIsolated-Verification.log`) and `FT_PetCommands_T04_Roam` in PIE (`Saved/Logs/BornToEndure.log`).
- [x] **Editor fixture & shared ImGui verification.** User placed terrain fixtures and Functional Test actors in `L_PetCommands`, rebuilt navigation, and ran all 5 scenarios to pass in the shared `Pet AI 시험` ImGui panel.

#### P05 — Pet 중심 일반 전투 및 Free 배회

**Status:** PLANNED

**Objective**　공통 공격 실행과 Pet 중심 표적 유지, Free의 전투·배회 전환을 검증한다.

**Requirements**　R02, R04, R07–R10, F02–F05, D04, H05 H07, M07

**Prerequisites**　P04 이동·실패 사유 계약.

**Current Implementation**　IsValidAttackTarget은 Enemy 자격과 현재 사거리를 한 번에 검사한다. 사거리 밖의 적도 추적 후보일 수 있다. 기존 SetAttackTarget은 AI 조준과 공격 타이머 시작까지 수행한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (태스크는 P03 Proposed) | Approaching, Attacking, 후보 선택·공격점 (Proposed) | 자격·획득·경로·발사 판정 분리 | 가까운 신규 적 때문에 표적을 바꾸지 않음 |
| Modify | Component/PetCombatComponent.h/.cpp | SetAttackTarget, StartAttack, ExecuteAttack, OnAttack, BuildAttackInfo, GetCurrentTarget | 받은 세대를 유지하고 발사 권한·유효성을 모든 재시작/발사 경로에서 검사 | 풀 재활성·Stop 직후 오발 차단 |
| Keep | Data/CombatDamageEvent.h/.cpp, Component/EnemyDetectorComponent.h/.cpp | FCombatTargetRef, GetCachedEnemies | 대상 참조 계약과 기존 BT 소비 경로 유지 | 피해 및 구·신 실행기 호환 |
| Modify | /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Approaching/Attacking | 사거리·도달·실패 전이 구성 | 새 행동만 Combat에 권한 부여 |
| Add | Proposed Tests/PetAITargetTests.cpp | 탐지·추적·발사 자격 (Proposed) | 적 생명 세대와 목적지 검증 | 표적 뒤바뀜 회귀 방지 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 적 후보·풀 세대·공격 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |
| Modify | Data/PetBaseDataAsset.h, AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | RoamSearchRadius, MinRoamDistance, RoamRetryInterval, MaxRoamAttempts, Roaming (Proposed) | 배회 설정·실행과 전투/Stop 전이 연결 | Free 배회 수명 명시 |

**Implementation Details**

- ObjectType Enemy 범위 조회는 제한 주기로 활성화하고 슬롯별 위상을 분산한다. 캐시 후보를 Actor별 중복 제거, 동일 월드·생존·피해 가능·허용 대상 확인. 자율 표적은 살아 있고 탐지/추적 범위와 전술 경계 내에 유효 지점이 있는 동안 유지한다. 유효성을 잃으면 발사 권한 해제→다른 후보를 한 번 평가한다. 동률 후보는 월드 내 안정 순서로 고른다.
- 사거리 밖 적에게는 SetAttackTarget을 호출하지 않는다. 무기/Stat 사거리와 후보 위치에서 §8 검증을 수행해 목적지로 이동한다. 공격 진입 시 세대가 고정된 표적을 Combat에 위임한다. 장비 변경·공격 속도 변경·시전 종료·타이머/외부 OnAttack도 현재 권한과 세대를 재검사한다. 사거리 이탈 시 Attacking 종료→재접근, Stop은 표적과 타이머 해제.
- 기존 AActor* 호출자는 SetAttackTarget 시점에 Capture하는 호환 진입점을 유지한다. 신규 AI는 이미 획득한 FCombatTargetRef를 전달한다. GetCurrentTarget의 Actor 조회와 기존 테스트를 보존하고, 발사체 호밍·무기 문맥에는 동일 검증 대상을 전달한다. Enemy 사망/Destroy/풀 전환을 재평가 신호 또는 주기 검사에서 잡고 각 발사 직전에도 확인한다.

- §9에 따라 P04 공통 검증을 사용하는 일반 공격 위치 공급을 제공한다. P05 단독으로 Guard 내부 자율 접근·발사와 실패를 실제 Nav에서 검증한다. P07 직접 지시는 이 공급과 같은 후보 검증을 재사용하며 검사 배치 수와 종료만 제한한다.
- Free는 전투 후보가 없으면 P04 공급자를 사용해 Roaming을 시작한다. 현재 도달 후보가 유효하면 요청을 유지한다. 배회 중 감지한 적에 대해 전투 접근이 적격이면 기존 이동을 회수하고, 전투 종료 후 배회 자격을 재평가한다.
- Stop, Recall 및 승인된 직접 의도에 대한 배회 회수는 실행 키 변경으로 검사한다. 이 단계에서 없는 직접 스킬·공격 실행은 정책 입력 Test Double로 확인하고 실제 연결은 P06–P07의 테스트로 검증한다.
- 실패 대상의 세대별 재시도 유예와 배회 후보 상한을 별도로 적용한다. 도달점이 없으면 Idle, 유효한 재시도 계기에서만 새 질의를 낸다. 미래 자율 상호작용의 순위는 시험 후보로만 확인한다.

**Editor and Asset Tasks**　ST의 Approaching/Attacking 태스크에 현재 Controller/Pet 읽기만 바인딩. 실제 Enemy 충돌 오브젝트형, 사거리 경계·시야 채널/피격 지점은 PetTest의 무기·장애물로 확인 후 고정. 신규 자율 탐지 대상으로 장치를 포함하지 않는다.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T05a | R04 R08–R10 | 표적 유지·탐지 범위 | 원래 적이 유효, 더 가까운 적 추가 | Follow와 Player에서 먼 Free/Guard로 탐색→원래 적 제거 | 기존 표적 유지 후 유효 후보 재선택, 먼 Pet도 자기 주변 탐지 | Functional |
| T05b | R04 R07 R09 R10 H05 | 사거리·Guard 자율 이동·Stop | Guard 안/밖 후보, 단절 Nav와 서로 다른 무기 사거리 | P05 공급으로 벽·경계·실제 Nav 실패, 복귀 전후 공격과 Stop 이후 발사 기록 검사 | 유효 경로·공격점에서만 발사. 반환↔공격 반복과 Stop 후 새 자율 발사 0. 실제 스킬은 P06에서 확인 | Functional |
| T05c | R04 H05 | 풀 재사용과 범위 밖 추적 | A를 획득한 뒤 같은 Actor를 다른 세대로 재활성 | 오래된 이동/공격 타이머 실행, 새 세대로 재획득 | 이전 세대 발사 0, 새 명시 획득만 성공 | World Automation |
| T05d | R04 R08 | 실패 후보와 유예 | 모의 경로 결과 및 시계 | 동일 세대 실패→유예→관련 변화·새 대상 → 재평가 | 실패 적 반복 요청 0. 다른 적 선택; 실제 Nav 실패는 T05b | Policy Automation |
| T05m | F02 M07 | 장치와 적 자격 구분 | 피해 가능한 일반 Actor와 준비 Enemy | 자동 획득 및 명시 공격 정책의 자격 함수 호출 | 자동 후보는 Enemy만, 일반 Actor의 명시 공격 자격은 UnsupportedTarget. 실제 발령은 T07f | Automation |
| T05e | R08 D04 H05 M07 | Free 배회와 전투 전환 | Nav 영역 및 이동 가능점, 웨이브 OFF | 배회 시작→유효 Enemy 활성→교전 후 제거→배회→Stop→Recall, 별도 실행에 직접 의도 주입 | 실제 도달 후보·이동 기록, 배회 요청 교체·전투 후 재개, Stop Idle, Recall/직접 의도 우선 | Functional |
| T05f | R02 R04 R08 M07 | 배회 실패와 새 기회 | 단절 Nav, 새 적과 미래 후보 대역 | 배회 한도→Idle→유예 만료/후보 변화. 별도 진행 중 Stop·직접 지시·Downed | 한도·유예 준수, 조건 변경 시 재개 가능, 권한 해제 후 낡은 재시도 0, 전투 우선 | World Automation |
| T05g | R04 R07 H05 | Stop 이전 발사체 수명 | 발사체가 비행 중인 시험 Pet | 발사 직후 Stop 또는 새 실행 권한 회수 | 새 발사 0. 기존 탄의 유효 적중은 기존 수명·피해 규칙대로 처리 | World Automation |

**Acceptance Criteria**　일반 공격은 유효한 표적 세대와 발사 권한에서만 새로 나감. Stop 이후 신규 발사 0회와 이미 발사한 탄의 후속 적중을 구분함. Free는 유효점으로 배회하고 적 발견·전투 종료·Stop·Recall에서 요청 교체와 도착 위치를 검증함.

**Build and Validation**　UHT/UBT, T05와 P02.ItemTransaction/P03.ProjectilePool/P07.WeaponAttackLease 회귀. 무기 발사·효과는 월드에서 확인.

**Compatibility and Risks**　기존 무기 교체가 StartAttack을 재호출할 수 있다. 기존 BT 및 독립 Combat 테스트의 명시적 대상 설정 권한을 유지한다.

**Rollback Boundary**　ST Pet의 전투 leaf만 비활성화하고 기존 BT·장비 경로 재검증. 세대 보호 변경은 별도 회귀 판정.

**Non-Goals**　새 피해 계산, 상태이상 재설계, 전역 Enemy 레지스트리.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 공격 중지와 재시작이 단일 권한으로 동작한 뒤 P06.

#### P06 — 수동 스킬 접근, 시전 보호 및 자동 스킬

**Status:** PLANNED

**Objective**　스킬별 접근과 실제 시전을 구분하고 세대별 종료 및 후속 의도를 검증한다.

**Requirements**　R03–R07, R10–R12, D02 D03 D07 D08, H03 H05–H07

**Prerequisites**　P04 공통 목적 이동, P05 실제 일반 공격, P02 스냅샷. P07 직접 공격은 승인된 정책 상태 Test Double로 대체한다.

**Current Implementation**　TryUseActiveSkill은 시전 스냅샷과 세대 보유. CompleteActiveSkillCast와 CancelActiveSkill에는 StartAttack 재개 경로가 있다. Effective skill 및 lease 로드 세대는 Combat 소유다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetCombatComponent.h/.cpp | TryUseActiveSkill, CompleteActiveSkillCast, CancelActiveSkill, ShutdownCombat | 종료 사유·시전 세대 통지(제안), 공통 정리 후 권한 기반 재개 | 동기 완료·취소·실패 분기 일치 |
| Modify | Character/Pet/PetCompanionCharacter.cpp, Character/Pet/PetCompanionAIController.h/.cpp | EnterDowned, 설정 적용, 시전 종료 수신 (Proposed) | 생존 게이트 후 대기 의도 재평가·콜백 해제 | Downed/제거 후 재시작 차단 |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Casting | 진입 전 지시 예약, 시전 중 이동·일반 공격 소유권 회수 | 일반 명령이 진행 중 시전을 끊지 않게 함 |
| Keep | Data/PetActiveSkillDataAsset.h, Combat/PetActiveSkillAssetPreloader.cpp | 스킬 정의·lease | 기존 Self/Enemy·아이템 override·쿨다운 유지 | 데이터 호환 |
| Keep | Tests/PetActiveSkillTests.cpp | FPetActiveSkillDefinitionTest | 기존 정의 검증 유지 | 스킬 정의 호환 |
| Add | Proposed Source/BornToEndurePetAITests/PetAISkillExecutionTests.cpp | 시전 접근·종료 시나리오 (Proposed) | 시험 모듈에서 실제 월드 및 실행 대역 사용 | 시험 모듈에서 Runtime으로만 의존 유지 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 즉시/지연 시전 및 중단 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |
| Modify | AI/Pet/PetCommandPolicy.h/.cpp, Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (Proposed) | UseSkill 접근·재검증·후속 정책 | ActiveSkill 이동 목적, 제한 권한, 완료 시 Follow/재개/보존 연결 | D02–D03 및 D07–D08 일치 |

**Implementation Details**

- 자동 스킬은 Alive·AutoSkill·자율전투 허용과 기존 조건을 만족할 때에만 평가한다. 직접 스킬은 유효 정의 식별·자격과 자원 정보를 스냅샷한다. Enemy형은 현재 목표 세대를 담고 실제 스킬 시전 범위·시야에 도달할 때까지 스킬 접근 권한만 부여한다. Self 효과는 기존 부상 아군/적 후보 조건을 따르고 불필요한 적 접근을 발행하지 않는다.
- Enemy형 수동 스킬은 미지정 Focus를 InvalidTarget으로, 이미 포착한 대상의 소실·재활성화는 TargetLost로 처리하는 기본안이다. 현재 범위 안·밖은 일반 공격의 XY AttackRange와 별개로 스킬의 실제 CastRangeCm 및 시야를 사용한다. 전투 허용 Guard는 경계를 지키며, 내부 스킬 위치가 없으면 전술을 보존하고 실패한다. Guard+Stop의 D02 예외는 스킬 접근·1회 시전에만 적용한다. 이동 도중 Stop은 유지하며 신규 일반 공격·자동 스킬은 차단한다. 실제 시전 직전 소유·생명·표적·사거리·시야·쿨다운·스킬 정의와 로드 완료를 재검증한다. 접근 버전과 효과 자산이 교체됐으면 요청의 의도와 일치하는지 판정하고 임의로 다른 스킬을 실행하지 않는다.
- 이동 시 쿨다운을 소비하지 않는다. 검증된 시전 개시에 기존 Combat 계약대로 시작한다. 리스너와 세대 접수를 TryUseActiveSkill 전에 준비하고 0초 종료는 반환과 한 번 대조한다. 실제 시전은 캡처한 효과 문맥 및 lease를 유지한다. 현재 데이터 모델의 OwnerPlayer 열거값은 Combat 적격성 분기에서 거부된다. 회복·명시 지원 효과의 기존 조건을 유지하고 미지원 효과는 값 정책만 검증한다.
- 정상 완료, 실패, 취소, 대상 세대 소실, 제거를 각각 원래 주문에 연결한다. D02–D03·D07 후속 효과와 D08 재개 자격은 §7에 따라 최신 의도와 비교한다. ST Pet의 Complete/Cancel·장비 변경 경로는 이전 발사 타이머를 임의 재시작하지 않는다. 현재 BT의 독립 실행 경로는 유지한다.

**Editor and Asset Tasks**　기존 DA_Skill_TestPowerShot, DA_Skill_TestHealingField 등은 재사용. 시험용 메모리 복제본으로 0초/지연, 쿨다운, 실패를 설정한다. ST의 Casting은 Combat 사실을 읽고 일반 전술 전이로 중단하지 않는다.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T06a | R05 R07 H05 | Focus 자격과 자동 재평가 | 유효·미지정·재활성 Focus, 쿨다운과 Self 조건 | 매개변수별 수동 요청 및 쿨다운/유효 스킬 변화에서 자율 평가 | Enemy 유효 스냅샷만 시전, 미지정·소실은 이유 기록. Self는 기존 조건. 같은 실행 중복 0 | Automation/Functional |
| T06b | R03 R05 R12 H03 H05 | 시전 보호와 최신 지시 | 지연 시전, 기존 Guard | Stop→Guard 변경→Recall, 별도 실행에 시전 전 접근→Recall | 시전 중 1회 정상 종료 뒤 Recall. 접근 중에는 시전·쿨다운 0회로 취소. 설정 최신값 보존 | Functional |
| T06c | R05 R06 H03 | 비정상 종료와 동기 완료 | 0초, 표적 소실, Downed, 제거, 효과 실패 각각 | 종료 중 재진입·옛 타이머도 호출 | 시전/잠금/타이머 잔류 0, 중복 통지·사후 발사 0 | World Automation |
| T06d | R05 | 스킬 교체 중 시전 | override A 시전, B 로드 지연 | 무기/스킬 교체 후 A 완료, 지연 로드 도착 | A는 캡처된 효과만 수행, 이후 요청은 현재 유효 B 검증 | World Automation |
| T06e | R05 R07 R10 D02 D07 H05 | 모든 전술의 Stop 적 스킬 | Follow·Free·Guard + Stop, 실제 스킬 사거리와 일반 공격 범위가 다름 | 정책 표를 매개변수화하고 대표 Guard 외부 접근 및 전투 허용 Guard·실패·최신 설정의 기본 경계를 확인 | Stop 셋 모두 정상 Follow·전투 허용. D02에서만 Guard 예외. 접근 쿨다운·새 발사 0, 실패·최신 설정 보존 | Policy Automation/Functional |
| T06f | R05 R07 D03 D08 H03 H07 | Self 완료 및 이전 공격 재개 | 기존 회복과 P05 일반 공격, 직접 Attack 순번은 정책 대역 | 회복·지원 버프, 공격→스킬 성공/실패, 대상 소실 또는 새 지시 주입 | 지원 Self는 기존 설정 유지. 유효한 공격만 재개. 직접 주문의 순번·종결과 실제 발사 재개 증거를 구분 | World Automation |
| T06g | R05 D07 H05 | 접근 중 유효 스킬 교체 | 적 대상 수동 스킬 접근, override B 지연 로드 | 접근 중 A 제거 또는 교체, 사거리·LOS와 표적 세대 각각 무효화 | 다른 스킬 발동 0, 의도 사유 기록, 쿨다운·기존 설정 유지 | Functional |

**Acceptance Criteria**　접근 중 쿨다운 소비·신규 일반 공격 0회. 시전 결과는 효과·세대 기준으로 한 번 확정. 신규 사용자 의도가 없을 때만 D02를 적용하고 D03/D07은 기존 설정 보존. D08의 유효 대상만 재개함.

**Build and Validation**　UHT/UBT, ST Compile, ActiveSkill.Definition/P04.Health/T06, 효과·투사체 실행은 월드 검증.

**Compatibility and Risks**　공격 잠금을 두 컴포넌트에서 따로 유지하면 해제 누락 가능. Combat 스냅샷에서 파생한다.

**Rollback Boundary**　새 종료 구독·Casting leaf·명령 연결을 함께 회수, 기존 스킬 데이터 보존.

**Non-Goals**　스킬 종류 추가, 이미 발사된 탄환 강제 소멸, 부활.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 스킬 접근·정상/실패 종결·최신 의도 검증 후 P07.

#### P07 — 직접 공격, Guard 검사 및 직접 탐색 통합

**Status:** PLANNED

**Objective**　AttackTarget의 전술별 행동과 검증용 InteractTarget을 공통 권한·이동·결과 수명에 연결한다.

**Requirements**　R03–R05, R07–R13, D01–D02 D05–D08, F02–F05, H03–H07, M07

**Prerequisites**　P02 대상 스냅샷, P04 공통 이동, P05 일반 공격, P06 스킬 접근·종료를 검증한 시험 DA.

**Current Implementation**　Combat의 SetFocus는 조준 회전이다. Radar의 후보 클램핑은 Guard 내부 실사격/도달 가능 판정으로 쓸 수 없다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
|---|---|---|---|---|
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp, AI/Pet/PetCommandPolicy.h/.cpp (P01 Proposed) | AttackTarget, InteractTarget, Recall | 하나의 직접 실행 권한 및 종결 계약 연결 | 스냅샷·순번을 보존하고 전술 재평가 |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P04 Proposed) | Approaching, Attacking, Interacting, Guard 검사 | 제한 후보 배치와 기존 Combat·검증용 상호작용 Task 연결 | 공격 접근/스킬 접근/상호작용 이동 공유 |
| Add | Runtime의 Pet 상호작용 계약 (Proposed, 위치는 P07에서 선택) | 자격·시작·종료·예약 경계 | 검증 Actor를 계약을 구현하는 한 소비처로 연결 | Runtime의 시험 구체 클래스 의존 차단 |
| Keep | Component/InteractionComponent.cpp, Interface/Interactable.h | PerformInteractionTrace, Interact | 플레이어 조준 및 상호작용 계약 조사·보존 | 상점·플레이어 입력 회귀 차단 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp, Tests/PetAITargetTests.cpp, /Game/Tests/PetAI/L_PetCommands (Proposed) | 검증용 대상·Guard 지형·권한 교차 사례 | 테스트 전용 Actor 또는 Test Double로 자격·예약·결과·실패 주입 | 운영 상자·기믹 없이 결과 검증 |

**Implementation Details**

- P02 스냅샷을 AttackTarget의 유효 대상·생명 세대에 연결한다. 방해되지 않은 자동 복귀는 유효 AttackTarget으로 교체 가능하며, Recall은 직접 지시 순번으로 교체한다. Focus 지정·해제는 실행에 영향이 없다.
- Guard 일반 공격은 명령당 §9의 제한된 검사 배치 1회. 현재 위치 및 투영된 후보의 실제 사거리·시야·경계·완전 경로를 검사한다. `ProvenOutside`, `SearchExhausted` 및 `NavUnavailable`에서 기존 Guard와 표시를 유지하고 종료한다. 실행 중 후보 또는 표적이 무효하면 최소 유효성 검사 후 종결하고 같은 명령에서 새 탐색 배치를 열지 않는다. 새로운 지시는 새 배치를 허용한다.
- Follow는 직접 공격 중 경계 예외를 부여한다. 더 가까운 적이 나타나도 유효한 표적을 유지한다. 살해가 확인되면 Completed, 대상 Destroy·세대 불일치는 TargetLost, 경로 무효는 Unreachable로 처리한다. 보상 조건부 OnEnemyKilled만으로 처치를 추정하지 않는다. 결과 확정 뒤 최신 전술을 재평가한다.
- InteractTarget은 검증용 Actor의 약참조·자격·수명 토큰·예약·접근점을 사용한다. 위치 도착과 예약을 재검증하고 같은 실행 ID에서 한 번 시작한다. 테스트 대상은 완료·실패·소실·취소 가능 여부와 늦은 통지를 주입한다. 접근부터 종료까지 적 발견에 따른 자동 전투 및 모든 자동 스킬을 막되 피해와 Downed는 정상 처리한다.
- §9의 보호 구간을 적용한다. 취소 가능하면 이전 이동/실행을 무효화한 뒤 대상의 확인으로 예약을 정리한다. 취소 불가라면 지시를 보류하며 Downed·제거는 Pet 쪽 권한만 즉시 회수한다. 대상이 실제 종결 시 예약을 해제하는 것과 늦은 결과가 새 Pet에 반영되지 않는 것을 각각 시험한다.

**Editor and Asset Tasks**　격리 레벨에 내부 사격점/기하학적 비겹침/후보 소진/단절·미구성 Nav를 배치한다. Interacting의 Approach→Start→Result 전이를 구성하고 접근점과 예약이 있는 검증용 대상을 배치한다. PetTest에서는 기존 사용과 비교하며 운영 Actor 제작은 후속 콘텐츠 범위로 둔다.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T07a | R04 R09 R11 | Follow와 Free 직접 공격 | 자동 대상 A, B는 Follow 경계 밖 | AttackTarget B→더 가까운 C 등장→B 처치 | B에 실제 발사·피해. 종료 후 Follow 경계/Free 배회 재평가 | Functional |
| T07b | R10 R11 H04 | Guard 배치 실패·재획득 | 내부점/비겹침/후보 소진/미구성 Nav | 각 Attack 후 같은 세대 자동 재탐지, Nav·사거리 변화, 새 명시 Attack | 유효 위치만 공격. 실패 뒤 Guard·표식 유지와 동일 후보 유예. 새 명시 요청은 새 배치 1회 | Functional |
| T07c | R04 R06 R11 H02 H06 | 대상 소실·오래된 경로 | 시전 중 공격 대기, 이동 중 풀 재사용 | Destroy·재활성·단절, 옛 완료 후 새 명령 | 낡은 표적 피해 0, 사유 구분. 새 명령의 요청은 계속 | World Automation |
| T07d | R03 R05 R07 R11–R12 D01 D02 D08 | Recall 교체 및 스킬 수행 | Stop 활성, 명시 Recall 및 적 A/B | Focus 변경→AttackTarget A→UseSkill B→완료. 별도 실행에 Attack A만 완료 | Focus 변경은 Recall 유지, Attack이 Recall 대체. 수동 스킬 완료는 D02·D08 평가. 별도 직접 일반 공격만 완료하면 Stop 유지 | Functional |
| T07e | R03 R09 R11 H06 | 자동 Returning 중 공격 | Follow Pet 경계 밖에서 복귀 중 | AttackTarget B→이전 이동 완료 통지→B 공격 종료 | 이전 이동 취소 및 요청 무효. 종료 뒤 Follow 경계 평가 후 필요 시 복귀 | Functional |
| T07f | R11 F02 | 지원하지 않는 공격 대상 | 일반 Enemy와 피해 가능한 일반 Actor | 자동 탐지 및 일반 Actor에 AttackTarget 발령 | 자동 후보는 Enemy만. 명시 공격은 UnsupportedTarget. 일반 Actor에 대한 공격·상호작용 0 | World Automation |
| T07g | R13 D05 D06 H05 M07 | 직접 탐색 우선 및 경계 예외 | Follow/Guard 밖 검증용 대상, 적과 Stop 혼합 | InteractTarget→기존 공격 회수→접근 중 피해→상호작용 성공 | 상호작용 실제 시작·완료 1회, 자동 스킬·신규 자율 발사 0, 피해 적용, 기존 전술·Stop 보존 | Functional |
| T07h | R06 R13 D07 H03 H06 M07 | 취소 가능·불가 상호작용 | 실행·예약·취소를 계측하는 검증 Actor와 두 Pet | 접근 교체, 취소 가능, 취소 불가 중 새 명령·Downed/제거, 대상 소실과 늦은 완료를 대조 | 접근은 교체, 보호 중 신규 행동 보류, 권한 즉시 무효화, 실행 종결이나 안전한 취소 확인에 예약 1회 해제, 오래된 결과 영향 0 | World Automation/Functional |
| T07i | R05 R10 R13 D02 D07 D08 | 스킬·Guard 및 직접 탐색 교차 | Guard+Stop, 밖의 적과 검증 대상, 실제 직접 공격 지원 | 스킬 중 새 Interact 발령, 별도 실행에 접근 실패 및 스킬 종료 후 이전 Attack 재개 검사 | 시전 보호 및 최신 탐색 우선. 실패 시 Guard 유지. 유효한 이전 Attack만 재개 | Functional |

**Acceptance Criteria**　Guard 검사는 명령당 한 배치, 실패 후 Guard·Anchor·표식 보존. Focus만 변경할 때 이동·공격 전환 0회. 기존 이동 세대가 새 요청에 영향 0회. 직접 탐색 중 자율 발사·스킬 0, 대상 실행과 피해/Downed·예약 해제를 실제로 검증.

**Build and Validation**　공통 빌드 및 T07a–T07i, T05·T06 회귀. 시나리오별 후보 배치 횟수, 대상 세대, 이전 Abort와 결과 ID를 기록.

**Compatibility and Risks**　후보 수 한계가 지오메트리 불가능 판정으로 잘못 변환될 위험. 검증 예산 소진은 불명으로 남긴다.

**Rollback Boundary**　AttackTarget·Guard 검사·InteractTarget 연결과 시험 Fixture를 회수하고 P05 일반 전투·P06 수동 스킬 경로를 복원한다.

**Non-Goals**　장치 피해 실제 구현, EQS 활성화.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 다음 단계 조건: 직접 공격·Guard·상호작용 결과가 검증되면 P08 입력에 연결.

#### P08 — 게임 입력·표식·관찰 화면과 통합 조작

**Status:** PLANNED

**Objective**　키보드와 HUD로 실제 명령을 보내고, Pet별 수신 사유와 진행 상태를 볼 수 있게 한다.

**Requirements**　R01–R13 사용자 조작, H07–H08, M04–M06

**Prerequisites**　P02–P07, 입력·표식 표시 방식 확정. 기능이 검증된 시험 편성 사용.

**Current Implementation**　PlayerCharacter가 Enhanced Input을 바인딩하며 DefaultPlayerController는 GameOnly/UIOnly/GameAndUI를 전환한다. 기존 PetSelectionWidget은 상세 보기, GameDebugActor와 PetDebugComponent는 월드별 ImGui와 지연 액션을 관리한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Player/PlayerCharacter.h/.cpp, Core/DefaultPlayerController.h/.cpp | SetupPlayerInputComponent, SetUpPlayerInputMode, UI 모드 전환 | 선택·명령 입력, Focus 설정·해제 및 Attack 발령, 지정 결과 스냅샷과 UI 포커스 검사 | 게임 플레이 입력 경로 제공 |
| Add | Proposed /Game/EnhacedInput/InputAction/ 아래의 IA_PetSelect1–4, IA_PetSelectAll, IA_PetFollow, IA_PetFree, IA_PetGuard, IA_PetStop, IA_PetAutoSkill, IA_PetSetFocus, IA_PetClearFocus, IA_PetAttack, IA_PetRecall, IA_PetUseSkill, IA_PetReset | Digital InputActions (Proposed) | 각 액션의 Started를 동일 명령 API에 연결 | 다른 키를 누른 채 입력해도 새 선택과 명령을 식별 |
| Modify | /Game/EnhacedInput/IMC_PlayerInputMappingContext, /Game/Bluepinrts/BP_PlayerCharacter | 매핑·InputAction 기본값 | 개별/전체 선택과 명령 키 연결 | 실제 게임에서 실행 |
| Modify | UI/PlayerHUDWidget.h/.cpp, /Game/UI/Main/WBP_PlayerHUDWidget | 전투 슬롯·명령 결과·Guard 표시 (Proposed) | 선택, 수신자별 사유, Guard 좌표의 화면 표시 | ImGui가 꺼진 게임에서도 피드백 |
| Modify | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, DrawSelectedPet, ApplyPendingAction | 조회·명령·회귀 시나리오 실행 및 결과 표시 | 기존 디버그 창 재사용 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | Scenario Registry, RunAll, Batch Runner (Proposed) | 등록된 시나리오를 지정 순서로 실행하고 결과 집계 | 일괄 테스트 자동화 |
| Modify | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, Run All 버튼, Batch Status (Proposed) | 공통 러너 호출 및 진행률·개별 결과·전체 결과 표시 | ImGui 테스트 조작 |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | Prepare, Execute, Cleanup (Proposed) | 시나리오별 초기화·실행·정리·Timeout 공통 처리 | 테스트 간 상태 오염 방지 |
| Modify | /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands, Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | FunctionalTest, 공통 러너 | 장애물·Nav·다중 Pet 입력·통합 시나리오를 추가 | 원본 PetTest와 웨이브 보존 |

**Implementation Details**

- 키 1–4/전체 0은 제안으로 두고 P00 충돌 검사 후 확정한다. 별도 Focus 지정·해제와 Attack 발령, 적 UseSkill, 전술·Recall·Reset을 Enhanced Input Started에서 동일 명령 계약에 연결한다. 결합 조작은 이번 Focus 지정 결과를 사용한다. Guard 지점은 Nav 검증을 거친다. 상점·보상·텍스트·ImGui 포커스에서는 명령 충돌을 시험한다.
- HUD는 전투 슬롯과 Player Focus, 각 명령의 대상·결과, Guard 표식을 원본 스냅샷으로 표시한다. 위젯 재생성 시 현재 값으로 복원하고 Delegate를 해제한다. InteractTarget은 운영 대상이 생기기 전 검증용 진입점을 사용한다.
- ImGui는 Player Focus, Pet별 표적·생명 세대, 실행 목적·순번·행동 세대·Move ID, 스킬 단계, 배회 위치, Guard 검사와 종결 사유를 표시한다. 기존 지연 액션에서 개별/Run All/Abort를 전달한다. 시험 모듈이 개발용 디버그 진입점에 실행 콜백을 등록하고 종료 시 해제하는 방식을 제안한다. 등록이 없으면 시험 실행 버튼을 숨긴다.
- PetTest의 ImGui에서 시나리오 선택·환경 준비·개별 실행·Run All·실패 사유 조회를 제공한다. 현재 월드에서 안전한 항목만 실행한다. 나머지는 필요 조건을 표시하고 개발자가 격리 레벨을 열어 같은 실행 흐름을 이어가게 한다. 맵 이동 시 기존 실행이 종료되고 정리가 확인된 뒤 다음 Fixture를 시작한다.
- Prepare→Execute→조건/이벤트/Timeout→Cleanup 검증→다음 순으로 실행한다. 점유와 비동기 스폰, Enemy 세대·웨이브·풀, 공격/시전 타이머, Delegate/경로/지속 효과/자산 로드, Subsystem과 예약까지 전후 비교한다. 완전 초기화가 필요하면 독립 월드나 레벨 재실행을 요구한다.
- 실패·Timeout은 정리 성공 시 계속한다. 정리 실패는 배치를 중단하며 재초기화할 때까지 다음 실행을 막는다. 중복 배치는 거부한다. Abort는 현재 실행을 정리하고 새 실행 없이 CANCELLED로 기록한다. SKIPPED는 실행 환경 미지원 또는 선행 조건 미충족 사유와 연결한다. 시나리오 ID, 경과 시간, 순번, GUID·요청·실행 ID, 결과·실패 사유와 집계를 표시한다.

**Editor and Asset Tasks**　원본 PetTest에서 UI와 ImGui를 확인한다. 독립 시험 맵에는 출발점·연속/단절 NavMesh·시야 벽·표적·4개 스폰 지점과 AFunctionalTest 기반 BP를 둔다. BP는 P03 공통 러너 시작/결과 통지→FinishTest만 담당한다. WBP 수정 전 실제 부모·트리·BindWidget과 입력 소비를 읽고 컴파일/저장/재로드한다. 구체적인 액션 키는 P00 충돌 조사 후 아래 조작안과 함께 확정.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T08a | R01 R05 | 키 1–4/전체·혼합 결과 | 4마리 중 1 Downed, 1 스킬 불가 | 게임 키로 개별/전체 UseSkill, 빈 슬롯 선택 | 요청 수신자·Accepted/Deferred/Rejected가 HUD와 실행 결과에 일치 | PIE/Functional |
| T08b | R10 R12 | Guard 표식 수명 | 2마리 같은 지점 Guard | 좌표 변경→위젯 재생성→Reset/제거, 지면 없는 곳 지정 | 표식 수·좌표·슬롯 일치, 실패는 기존 표식 유지, 잔류 0 | Functional/PIE |
| T08c | R01 R11 | 입력 격리·표시 동등 | 상점/상세/보상 화면과 ImGui on/off | 같은 단축키·기존 이동/기본 공격/상호작용 시험 | UI에서 게임 명령 0, 게임에서 1회, HUD/ImGui/러너의 결과 ID 일치 | PIE |
| T08d | H08 M05 | Functional Fixture 재사용 | 격리 레벨, ImGui 끔 | 같은 World에서 두 Fixture와 Timeout 실행, 정리 실패 주입 또는 새 레벨에서 복원 | 검증된 정리 후에만 다음 실행. 복원 불가 시 안전한 재초기화 필요 | Functional |
| T08e | H08 M04 | PetTest에서 일괄 실행 접근 | PetTest에서 지원·격리 필요·실패·Timeout 사례 | 개별 실행과 Run All 접근, 필요 시 안내된 격리 레벨에서 진행 | PetTest에 시작/결과 접근 가능. 실행 환경과 실제 순서/집계 일치. 정리 확인 후 다음 실행 | ImGui/Automation |
| T08f | H08 M04 | 일괄 실행 중단 | Run All 실행 중인 시나리오 | 실행 중 Abort 요청→현재 테스트 정리→전체 종료 | 진행 중 요청과 Actor 정리. 다음 시나리오 실행 0. 중단 결과 기록 | ImGui/Functional |
| T08g | R11 H03 | Focus·Attack 입력 분리 | 두 Pets와 Enemy A/B, 조준 실패 지점 | A 지정→A 공격, B로 지정만 변경→다른 Pet B 스킬, 실패 결합 입력 | 기존 A 행동 유지, B Payload 분리, 실패 결합 입력의 신규 발사 0, HUD/ImGui 결과 일치 | PIE |
| T08h | H08 M04 M05 | Cleanup 실패·환경 필터 | 미지원 환경 및 Cleanup 실패 주입 | 지원 시나리오 필터→Run All→중복 요청→Cleanup 실패 | 미지원 SKIPPED, 중복 거부. Cleanup 실패 후 다음 실행 0. 재초기화 전 상태 유지 | ImGui/Automation |

**Acceptance Criteria**　실제 조작으로 Focus와 Attack의 독립성 및 UI 포커스 격리를 확인함. 각 Fixture 정리 이후에만 다음 테스트가 시작함. 실패·Timeout은 집계, Cleanup 실패와 Abort는 다음 시작 0회, ImGui 비활성 상태에도 공통 테스트 실행 가능.

**Build and Validation**　UHT/UBT, BP·WBP·IMC·맵 재로드, 실제 입력·시각 검증, T08a–T08h 및 기존 상세/상점/보상 선택 회귀를 실행한다.

**Compatibility and Risks**　기존 Pet 상세 선택과 명령 선택이 결합되면 상점 수신자가 바뀔 수 있다. HUD가 시뮬레이션 상태를 수정하지 않게 한다.

**Rollback Boundary**　입력 매핑·HUD·표식·Batch UI 및 시험 Fixture 확장을 회수하고 P03 개별 러너와 명령 계약을 유지한다.

**Non-Goals**　운영 맵 배치, 새 입력 프레임워크, 일반 UI 개편.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 모든 명령이 정상 게임 진입점과 시험 편성에서 통과하면 P09.

#### P09 — 운영 DA 전환·회귀·레거시 정리

**Status:** PLANNED

**Objective**　참조를 확인한 Pet부터 전환하고 최종 통합 증거로 기존 경로의 은퇴 여부를 결정한다.

**Requirements**　R01–R13, D01–D08 통합, F01–F05 경계 회귀, H07 H08 M05 M06

**Prerequisites**　P00–P08 통과. 해당 DA·BP·테스트별 참조 목록과 복구 기준점 확보.

**Current Implementation**　라이브 저장 레지스트리에서 DA_Pet_Test_01·02 및 BP_PetCompanionAIController의 BT_Pet 역참조와 성능 시험 BT의 BB_Pet 역참조를 확인했다. P01.Lifecycle은 BB OwnerActor와 누락 BT 실패를 직접 검사한다. 별도 BP 성능 시험 자산도 있다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | /Game/Data/Pets/DA_Pet_Test_01, /Game/Data/Pets/DA_Pet_Test_02 | 실행기·StateTree 참조 | 한 번에 한 DA 전환 후 동기/비동기 재로드 | 회귀를 특정 데이터로 격리 |
| Keep | /Game/Data/DataTableRow/DT_Pet, /Game/Maps/PetTest, /Game/Maps/PetAITest_BP_CPP | 행 이름·테스트 환경 | 동일한 행과 기존 게임 진입점으로 검증 | 소유·보상·시험 호환 |
| Modify | Tests/PetLifecycleTests.cpp, DebugCode/PetDebugComponent.cpp | 수명 단언·실행기 표시 | 활성 실행기·Owner·단일성 중심 단언, BT 전용 시험은 별도 fixture | 운영 DA 변경 뒤에도 무효 초기화 검출 |
| Move | AI/Pet/BTService_PetRadar.cpp, AI/Pet/BTService_PetActiveSkill.cpp | 탐색·스킬 시작 권한 | 각 전환 DA에서 P05/P06의 단일 실행 경로로 이관 | 같은 Pet에서 중복 평가 방지 |
| Replace | /Game/AI/Pet/BT_Pet, /Game/AI/Pet/BB_Pet | 운영 행동·파생 BB | 전환한 Pet의 실행 참조를 ST와 C++ 원본 조회로 교체 | 정책·대상 중복 제거 |
| Remove | Character/Pet/PetCompanionAIController.h/.cpp, Data/PetBaseDataAsset.h | 구 BT 시작/BehaviorTree 필드 (조건부) | 모든 참조·이전 저장 데이터 지원 종료 시 별도 승인으로 제거 | 남은 사용 시 deprecated 보존 |
| Remove | AI/Pet/BTTask_MoveToAttackPosition.h/.cpp, AI/Pet/BTService_DetectEnemy.h/.cpp (조건부) | 구 태스크·서비스 | 네이티브/Content/시험 참조가 모두 0일 때만 제거 | 참조 중인 BP 로드 실패 방지 |
| Keep | BornToEndure.Target.cs, BornToEndureEditor.Target.cs, Config/DefaultGame.ini | Game/Editor 타깃·Cook 설정 감사 | Shipping 모듈 목록과 Cook 결과를 먼저 대조 | 실제 이슈가 있을 때 해당 설정 변경을 별도 승인 |
| Modify | Config/DefaultGame.ini (조건부) | Packaging Cook 제외 (Proposed) | 기본 Cook 규칙에서 시험 경로가 포함되는 경우에만 시험 경로 제외 검증 | 개발용 레벨 배포 차단 |

**Implementation Details**

- 1차는 기존 운영 DA 중 하나만 이행, 새 프로세스에서 시작 무기·스킬·장비·초기 Owner·UI·웨이브를 검증한다. 2차는 다른 DA, 다른 장비, 네 슬롯 혼합을 재검증한다. 추가 DA나 파생 BP가 있으면 P00 목록과 P09 범위를 대조하고 현재 승인 범위를 적용한다.
- 일반 회귀는 Stat/Item·시너지·상태이상·풀 공유·투사체·기본/override 스킬·적 피해·보상·상점·상세·ImGui 및 Nav를 포함한다. 기존 콜백 경로와 데이터 로딩 실패 사례를 보존한다.
- 기존 BT/BB, Radar/Attack/Skill 서비스·태스크는 미이행 DA, 성능 테스트용 BP, 이전 저장 패키지의 참조를 별도 검사한다. 삭제 가능 집합과 보존 집합을 구체 파일별로 기록한다. 삭제는 기능 출시의 전제 조건이 아니다. 번들 전부가 레거시를 졸업한 경우에만 선로딩·컨트롤러·테스트의 구 분기와 필드를 같은 변경에서 제거한다.

- 전환 전 운영 맵·DA·BP 및 Runtime 호환 ST의 저장·간접 참조를 감사한다. Probe·에디터 전용 Task·시험 클래스/레벨의 재귀 참조가 0인 ST만 운영 DA에 연결한다. P08의 운영 UI와 테스트 코드는 타깃별로 분리한다. Shipping UBT와 승인된 Cook을 실행하고 로그·AssetRegistry/패키지 목록과 모듈 의존성을 대조한다. 제외 규칙은 실제 Target/Packaging 설정을 조사한 뒤 P09 변경 계획에 명시한다.

**Editor and Asset Tasks**　Reference Viewer, BP 컴파일·저장·재로드, 테스트 맵과 시작 맵 로드, 선택 실행기 확인. `/Game/AI/Pet/BP_PetCompanionAIController` 기본값에 살아 있는 BT 참조가 있으면 역할과 파생 사용처부터 확인해 별도 계획에 포함한다. 핵심 에셋을 파일 시스템으로 이동·삭제하지 않는다.

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T09a | R01 R04–R06 M02 | 실제 데이터 두 종류 전환 | 보호한 이전 DA와 운영 DT/시작 Player | 각 DA별 재시작·스폰·장비 교환·스킬·제거, P00 결과 비교 | 실행기 하나, 시작 장비·스킬·HP·알림·풀 사용권 정상 | World Automation/PIE |
| T09b | R01–R13 D01–D08 | 네 Pet 최종 통합 | 다른 전술·스킬·속도, 적과 벽이 있는 월드 | I01–I04, I07–I08을 시험 월드에서 실행하고 교차 시전/제거 후 재소환 | 각 GUID별 기대 행동, 기존 수신자/세대 오염 0 | Functional |
| T09c | F03 M02 | 성능·참조·복구 | 측정 조건이 기록된 1/4마리 환경 | 동등 기능 BT/ST와 신규 기능 부하를 분리 측정, DA 원복·재로드 | §10의 각 측정 결과와 비교 제약, 구 참조 보존/0 증거, 기존 BT 복구 | 성능/자산/PIE |
| T09d | M06 H08 | 시험 참조 분리와 Shipping/Cook | Probe, 에디터 시험 타입, Runtime ST 및 운영 DA 공존 | DA 전환 전 재귀 참조 감사, Game Development 및 Shipping 빌드·Cook 결과 비교 | 운영 DA/ST에 Probe·Editor Task 전이 참조 0, 시험 코드·에셋 Cook 유입 0 | UBT/Cook/Asset Audit |

**Acceptance Criteria**　R01–R13과 Part III 통합 통과, DA별 저장·재로드 및 단일 Brain, 사용자 조작·세대 격리, 기존 회귀, 복구, Shipping/Cook 테스트 분리 증거 확보.

**Build and Validation**　공통 UBT 및 기존 BornToEndure.Pet, 신규 정책·월드·Functional 그룹과 I01–I09. 별도 승인한 Shipping UBT·Cook 후 운영 에셋 로드·패키지 목록·테스트 코드 제외·레거시 참조를 확인한다.

**Compatibility and Risks**　BP 직렬화와 태스크 에셋은 소스 참조 검색만으로 파악할 수 없다. 제거 가능한 파일과 동작 전환을 구분한다.

**Rollback Boundary**　DA별 원래 BT 참조·실행 선택으로 복귀. 삭제 단계는 소스·에셋·재저장된 참조자를 하나의 복구 단위로 보호한 뒤 실행.

**Non-Goals**　Enemy 전투 재설계, Mounted/장치/EQS의 실제 출하, 무조건적인 BT 에셋 삭제.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 각 최종 요건 증거 확인 전 전체 완료로 표시하지 않는다.

## Part III. 통합과 추적성

### 요구사항 → 단계 → 테스트

아래 파일은 책임 위치다. 신규 파일은 Part II의 Proposed 표기를 따른다. 기존 R01–R12 ID를 유지하고 직접 탐색에 R13을 추가했다. 증거는 각 테스트의 실제 결과·로그·요청 ID를 실행 후 연결한다.

| Requirement | Decision ID | Responsible Phase | Related Files | Required Tests | Acceptance Evidence |
|---|---|---|---|---|---|
| R01 고정 슬롯 | — | P02, P08 | PetManagerComponent, PlayerHUDWidget | T02a, T02b, T02c, T02e, T08a | 슬롯/수신자 GUID·부분 결과·UI 일치 |
| R02 Idle | D04 | P03–P05 | PetStateTreeTasks, PetCompanionAIController | T03b, T03e, T05f | 조건 없을 때 변위·신규 요청 없음 |
| R03 Returning | — | P04, P07 | PetCompanionAIController, ST_PetCommand | T04a, T04c, T04e, T07e | 복귀 도착 및 세대 취소, 새 의도 전환 |
| R04 일반 전투 | D01, D08 | P05–P07 | PetCombatComponent, PetCompanionAIController | T05a, T05b, T05c, T05d, T05g, T07a | 세대별 표적, 실 발사/피해와 신규 권한 |
| R05 능동 스킬 | D02, D03, D07, D08 | P01, P06–P08 | PetCombatComponent, PetCommandPolicy, ST_PetCommand | T01d, T06a, T06b, T06c, T06d, T06e, T06f, T06g, T07i | 권한·접근·효과·쿨다운과 후속 전술 |
| R06 Downed | — | P01–P03, P06–P07 | PetCompanionCharacter, PetCompanionAIController | T01b, T02b, T03b, T06c, T07h, T09b | 이전 이동·시전·예약 회수와 거절 |
| R07 Stop | D01–D05, D07 | P01, P04–P07 | PetCommandPolicy, PetCombatComponent | T01b, T04b, T05b, T05e, T05g, T06e, T06f, T07d, T07g | 자율 권한 차단과 명시 권한 범위 |
| R08 Free | D04 | P04–P05, P07 | PetBaseDataAsset, PetCompanionAIController | T04f, T05a, T05e, T05f, T07a | 도달 가능한 배회·전투 전환·재개 |
| R09 Follow | D06 | P04, P07 | PetCompanionAIController, ST_PetCommand | T04a, T07a, T07e, T07g | 대형·경계 히스테리시스 및 예외 해제 |
| R10 Guard | D02, D06, D07 | P04, P06–P08 | PetCompanionCharacter, PetAITargetTests, PlayerHUDWidget | T04b, T04f, T06e, T07b, T07g, T07i, T08b | 한 배치·사유별 실패, Guard·표식·Anchor 보존 |
| R11 Focus 및 직접 공격 | D01, D08 | P01–P02, P05, P07–P08 | DefaultPlayerController, PetManagerComponent, PetCombatComponent | T02d, T07a, T07b, T07c, T07d, T07e, T07f, T08g | Focus 독립, 실제 발사 대상·스냅샷·권한 |
| R12 Reset 및 Recall | — | P01–P02, P04, P06–P08 | PetCommandPolicy, PetCompanionAIController | T01b, T01e, T02e, T04b, T06b, T07d, T08b | Reset 순번, 설정 보존, Recall 교체와 도착 |
| R13 직접 탐색 | D05–D07 | P01, P04, P07–P08 | PetCommandPolicy, PetStateTreeTasks, PetAIWorldScenario | T01d, T01e, T04f, T07g, T07h, T07i | 검증 대상 실행·피해·예약, 적 무시, 실패 후 전술 |
| F01 Mounted | — | P01, P03–P04 | PetCommandPolicy, PetCompanionAIController | T01m, T03d, T04c | 이동 지시 거부 및 재소유 세대 검증 |
| F02 장치 | — | P05, P07 | PetAITargetTests, PetAIWorldScenario | T05m, T07f | 자동 적 제한과 UnsupportedTarget |
| F03 EQS | — | P04–P05, P09 | PetAINavigationTests, PetCompanionAIController | T04e, T04f, T09c | 공급자 경계와 낡은 결과 차단, 비용 기록 |
| F04 미래 상호작용 | D05–D07 | P05, P07 | PetAIWorldScenario, PetStateTreeTasks | T05f, T07g, T07h | 모의 우선순위와 자격·예약·수명 |
| F05 탐색 평가·실패 반응 | — | P04–P07 | PetCompanionAIController, PetCommandPolicy | T04f, T05f, T07b | 후보 근거 및 실패 사유 관찰 |

### D01–D08 적용

| ID | 책임 단계 | 실제 검증 | 계획 반영 |
|---|---|---|---|
| D01 | P01, P07 | T01d, T07d | 직접 일반 공격 완료 후 Stop 유지 |
| D02 | P01, P06–P07 | T01d, T06e, T07i | Guard 스킬 경계 예외, 정상 완료 Follow·Stop 해제 |
| D03 | P01, P06 | T01d, T06f | 회복·버프 완료 후 Stop 및 전술 유지 |
| D04 | P01, P05 | T01d, T05e | Free+Stop에서 배회 해제·Idle |
| D05 | P01, P07 | T01d, T07g | 직접 탐색 완료 후 기존 전술·Stop |
| D06 | P01, P04, P07 | T01d, T04f, T07g | 직접 탐색 이동의 일시적 경계 해제 |
| D07 | P01, P06–P07 | T01d, T06e, T06g, T07h | 실패 시 기존 전술·Stop 유지 |
| D08 | P01, P06–P07 | T01d, T06f, T07i | 이전 공격 유효성과 최신 의도 재검증 후 재개 |

### H01–H08, M01–M07 적용

| ID | 기존 문제 | 수정 섹션 | 책임 단계 | 검증 테스트 | 반영 상태 |
|---|---|---|---|---|---|
| H01 | StateTree 실행 계약 | §8 이벤트·전환 | P03 | T03e | 계획 반영 |
| H02 | 같은 Leaf에서 의도 변경 | §8 실행 키·재선택 | P03–P04 | T03e, T03f, T04e | 계획 반영 |
| H03 | 입력 인과와 재진입 | §7 순번·종결 | P01–P02, P06–P07 | T01d, T01e, T02e, T06b, T07h | 계획 반영 |
| H04 | Guard 불가 판정 | §9 유한 배치 및 보존 | P07 | T07b | 계획 반영 |
| H05 | Stop 및 스킬 개별 권한 | §7, §9 | P01, P05–P07 | T05g, T06e, T06f, T07g | 계획 반영 |
| H06 | 이동 즉시 완료 | §8 조기 통지·Abort | P04, P07 | T04e, T07c | 계획 반영 |
| H07 | 후속 기능에 의존하는 검증 | Part II 선행 조건·대역 | P00–P09 | T01d, T02d, T03e, T04f, T06f | 계획 반영 |
| H08 | 환경 격리 및 오염 | P08 Fixture와 Cleanup | P03, P08–P09 | T03f, T08d, T08e, T08h, T09d | 계획 반영 |
| M01 | Task 종결 처리 | §8 Running·Completed | P03 | T03e | 계획 반영 |
| M02 | Brain 수명 | §8 소유·자동 시작·재소유 | P03 | T03a, T03d, T03f | 계획 반영 |
| M03 | Instance Data | §8 키 격리·Context 수명 | P03 | T03f | 계획 반영 |
| M04 | Run All 범위 | P08 환경 필터·중단 | P08 | T08e, T08f, T08h | 계획 반영 |
| M05 | 테스트 레벨 역할 | §2, P00/P03/P08 | P00, P03, P08 | T00c, T03b, T08d | 계획 반영 |
| M06 | Shipping 분리 | P08 Fixture, P09 Cook | P00, P08–P09 | T00c, T09d | 계획 반영 |
| M07 | 자율 상호작용 확장 | §9, §11 | P05, P07 | T05f, T07g, T07h | 계획 반영 |

### 최종 설계 검토 A01–A15

상태는 이번 문서 개정 판정이다. 실행 증거는 책임 단계에서 별도로 기록한다.

| ID | 판정 | 근거 및 검증 |
|---|---|---|
| A01 | Resolved | §7에서 일시 중단과 최종 종결을 분리. P01 T01d와 P06 T06f에서 원래 순번·새 실행 세대·종결 1회 확인 |
| A02 | Resolved | §8 감지 주체와 계기 지정. P03 T03e에서 이벤트·동일 키, P04 T04a, P05 T05a/T05b/T05f, P06 T06a에서 실제 변화 검증 |
| A03 | Resolved | P04 공통 위치 검증, P05 자율 공격점, P06 스킬 접근, P07 직접 주문의 검사·종결로 분리. T05b/T07b에서 재사용 확인 |
| A04 | Resolved | §9에서 Guard 실패 이유를 자율 유예와 공유. P05 T05d, P07 T07b에서 직후 재획득과 명시 재지시 검증 |
| A05 | Deferred to phase validation | 현재 타깃과 핵심 export 확인. Editor 모듈은 DEFAULT. P03 링크 및 Development 타깃 분리, P07/P08 계약·등록 수명, P09 T09d Shipping/Cook 검증 |
| A06 | Resolved | P03 Probe와 P04 Runtime 트리의 참조를 분리하는 기본안. P09 T09d에 운영 DA/ST 전이 참조 0건과 Cook 확인 |
| A07 | Resolved | §9에서 취소 가능·불가 및 대상의 예약 종결 책임 구분. P07 T07h |
| A08 | Resolved | 가이드 R05의 전술 공통 완료 정책, P06의 비Stop Guard·Focus·스킬 정의 재검사. T06a/T06e/T06f/T06g |
| A09 | Resolved | P04 자율 실패 후 경계 제한 유지와 유예·재평가, 명시 Recall 실패 구분. T04c |
| A10 | Resolved | P04 반경·투영 오프셋과 복귀 열림/닫힘, 전투 유지 조건. T04a/T04d/T05b에서 검증 |
| A11 | Resolved | §10 유한 배회와 유예 후 새 기회 감지, 권한 해제 시 정리. P05 T05e/T05f |
| A12 | Resolved | 공통 검증의 World 금지 문구를 실행 방식별 격리로 교체. P08 T08d/T08h |
| A13 | Resolved | PetTest에서 개별/Run All을 시작하고 필요할 때 격리 환경으로 안내. P08 T08e/T08h |
| A14 | Resolved | §10 동등 기능 비교와 신규 부하를 구분. P00 기준선, P09 T09c/I05 실측 |
| A15 | Resolved | P04–P07 기존 ID의 대역·실제 실행 범위를 구분하고 P06 과제는 P05에서 제외. T04b/T04e/T05b/T05d/T06a/T06e/T07b/T07h |

**자체 리뷰.** 확정 사양은 가이드 R/D/F에 두고 이 계획에는 원인·수명·단계·증거를 연결했다. H/M 추적표는 유지한다. P00의 읽기 및 기준선 준비에 추가 설계 결정은 없으며 실제 단계 수행에는 AGENTS.md를 적용한다. 런타임 전환, 이동 콜백·Nav, 시험 모듈 링크 및 성능은 해당 단계에서 확인한다.

### 단계별 기능 지원

P01은 순수 정책, P02는 소유·대상 배분까지 제공한다. 아래 표의 통합은 P08 운영 진입점과 P09 DA별 롤아웃 검증을 전제로 한다.

| 기능 | 정책·대역 | 첫 기본 실행 | 통합·운영 적용 |
|---|---|---|---|
| Idle·단일 Brain | P01 생존, P03 시험 상태 | P03 | P08 관찰, P09 DA 전환 |
| Follow·Guard·Recall | P01 정책 | P04 | P07 직접 지시 교체, P08–P09 |
| Free·Roaming | P01/P04 자율 후보 | P05 | P07 직접 지시·전투 교차, P08–P09 |
| Stop | P01 권한 | P04 복귀, P05 일반 공격·배회 | P06 스킬, P07 직접 요청, P08–P09 |
| Focus 지정 | P01 분리, P02 스냅샷 | P02 C++ | P08 입력, P09 |
| AttackTarget | P01·P02 정책/배분, P05 일반 공격 재사용 | P07 | P08–P09 |
| 자동·직접 스킬 | P01 의도, P04 목적 이동 | P06 | P07 실제 Attack/Interact 교차, P08–P09 |
| Guard 공격점 검사 | P01 판정 효과, P04 공통 검증 | P05 자율 위치 공급, P07 직접 명령 검사 한도·실패 정책 | P08–P09 |
| 직접 탐색·미래 상호작용 | P01 정책·P05 미래 후보 대역 | P07 검증 대상 | P08 검증용 화면, P09 계약 회귀 |
| 입력·HUD | P02 C++ 배분 | P08 | P09 |
| ImGui 개별·일괄 | P03 공통 판정 | P08 | P09 시험/운영 분리 |

### 최종 통합 절차

| 시험 | 초기 조건과 조작 | 합격 기준 |
|---|---|---|
| I01 네 Pet과 스냅샷 | 서로 다른 GUID·전술·적 A/B. Pet 1 Attack A→Focus B→Pet 2 Attack/UseSkill B→전체 Recall. 한 마리 제거·빈 슬롯 재등록 | A/B 동시 의도 독립, 기존 표적 변경 0. 수신 결과와 실제 효과 일치, Downed·신규 GUID로 이전 실행 0 |
| I02 Guard 검사와 이동 세대 | 내부점 가능·비겹침·후보 소진·Nav 불가에서 Attack. 이동 중 표적 세대 또는 경로 변경 | 명령당 한 배치, 실패별 이유 기록. 실패에서 Guard·표식 보존 및 필요한 복귀. 옛 요청 피해 0 |
| I03 Recall·Reset·화면 | 네 Pet 분산, Guard·Stop·AutoSkill 끔. Recall 동안 Focus 변경 후 도착. 이후 Reset 전후 입력, UI 재생성 | Focus만 바꾸면 Recall 계속. 도착 뒤 원래 전술·표식, Reset 뒤 Follow·전투 허용과 AutoSkill 유지. HUD/ImGui 일치 |
| I04 게임 수명·회귀 | 스폰→상점/보상 장비→스킬/시너지/상태이상→시전 중 사망·Downed·제거 및 풀 재사용·레벨 종료. 즉시 콜백 포함 | 기존 HP·장비·보상·풀·lease 계약 일치. 오래된 세대의 피해·구독·예약 및 새 발사 0 |
| I05 성능과 실행기 | 동등 기능 BT/ST 비교와 신규 기능 부하를 1/4마리에서 별도 측정, DA 복구 시도 | 실행기 중복 0, 두 측정의 조건·지표와 비교 한계 기록, 원래 BT 복구 확인 |
| I06 일괄 오케스트레이션 | 정상·실패·Timeout·SKIPPED와 Abort 및 Cleanup 실패를 각각 검증 | 지정 순서와 결과 집계 일치, 정리 성공 뒤에만 진행. Abort·Cleanup 실패 후 신규 실행 0 |
| I07 Free 배회·직접 탐색 | Free 배회→적 발견→교전 끝→배회. Follow/Guard 밖 검증 대상으로 Interact하며 근처 적 및 피해 주입 | 목적지·전투·배회 전환 확인. 탐색 우선, 자동 전투와 자동 스킬 0, 피해 적용, 결과·예약 해제 및 전술 유지 |
| I08 Stop 스킬과 재개 | Stop·Guard 밖 Enemy 스킬, 회복, 접근 실패, 최신 전술 변경, 공격 A 중 스킬 B를 각각 실행 | 접근 중 스킬 권한만, 정상 적 스킬 후 Follow·Stop 해제, 회복·실패는 보존. 이후 최신 의도와 일치하는 A만 재개 |
| I09 Shipping·Cook | 시험·운영 에셋이 공존하는 P09 후보에서 Shipping 빌드와 Cook | 운영만 로드, 시험 전용 코드·에셋 유입과 운영 상호 참조 0. 빌드/Cook/참조 증거 별도 보관 |

### 레거시 제거 목록과 최종 합격선

| 대상 | 선행 조치 | 제거 또는 유지 기준 |
|---|---|---|
| BT_Pet, BB_Pet, Controller의 StartedTree/BehaviorTreeAsset/SetAndRunBehaviorTree와 DA.BehaviorTree | 스폰 preload·동기 Init·BP CDO·파생 DA·기존 테스트별 전환 | 남은 BT fixture/성능 맵/지원 대상 이전 데이터가 쓰면 보존. 전환 후에도 이름 변경이나 물리 삭제는 별도 승인 |
| BTService_PetRadar, BTService_PetActiveSkill, BTTask_PetAttack | 새 ST에 단일 탐색·시전·공격 권한 이관 | 레거시 자산의 최종 참조가 없어야 클래스 제거 가능 |
| BTTask_MoveToAttackPosition, BTService_DetectEnemy | 실제 참조자를 에디터에서 식별. DetectEnemy 소스는 ABaseEnemy 기준, 새 경로는 ABaseEnemyCharacter 기준 | 이름 유사성을 사용 근거로 삼지 않는다. 무참조 증거와 시험 에셋 로드 성공 때만 제거 |
| Player의 EnemyDetectorComponent, Pet의 DetectionSphere, 기존 상세/보상 선택 | 다른 게임·BP 소비처 확인 | 신규 경로가 사용하지 않아도 독립 사용처가 있으면 유지. 장비·Stat·적 AI·데이터 행은 이행 대상 밖 |

최종 합격은 R01–R13과 D01–D08 시험, I01–I09 증거, BP/ST 컴파일·저장·재로드, 실제 키 입력과 시각 확인, Shipping 빌드·Cook 분리를 요구한다. H/M 보완은 위 표의 실행 근거로 확인한다. F01–F05는 확장 경계까지만 검증한다. BT/BB·BP 참조가 남아 있는 데이터와 시험은 보호한다. 실제 레거시 삭제는 참조 감사 및 별도 승인 후 시행한다. P00 기준선의 빌드·Automation·PIE 결과는 P00 진행 기록에 있다. P01 명령 정책, P02 고정 슬롯·명령 배분, P03 시험 DA 단일 StateTree 실행기·전환·격리 Functional 및 실제 PIE 결과는 각 단계 진행 기록에 있다. P04 is complete (all T04a–T04f Automation and PIE Functional checks passed). P05–P09 and I01–I09 remain unexecuted.

The Pilot uses `/Game/AI/Pet/ST_PetCommand` and all P04 acceptance criteria are verified. Ready to plan P05 (Pet-centric normal combat and Free roaming). Production Pets still use their existing Behavior Trees.
