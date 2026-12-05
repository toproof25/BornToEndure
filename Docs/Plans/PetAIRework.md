# Pet AI 재설계 및 이행 계획

기준일 2026-12-05 · `main@0798993` · 설계 상태 **제안** · 구현 및 게임 테스트 **NOT RUN**

범위는 [계획 가이드](../Guides/PetAIReworkPlanning.md)의 R01–R12다. F01–F03은 확장 계약만 다룬다. 이 문서의 Proposed 이름은 후속 작업의 설계 식별자다. 각 단계 착수 시 해당 파일·에셋의 Change Plan과 별도 승인이 필요하다.

## Part I. 전체 설계

### 1. 요약

**StateTree 한 개가 Pet 한 마리의 현재 행동을 실행하고, C++가 명령 수락과 유효성을 판정하는 구조**를 권장한다. 기존 Character가 생존 상태를, Combat이 발사·시전·쿨다운을 계속 소유한다. 첫 적용 대상은 격리한 시험용 Pet이다. 기존 BT Pet과 같은 월드에서 동작을 비교한 뒤 DA 단위로 전환한다.

현재 가장 큰 공백은 AI 종류보다 명령 계약이다. 플레이어 주변 후보를 주기적으로 덮어쓰는 구조에 Free나 Focus를 붙이면 표적과 이동 요청의 소유자가 불분명해진다. 시전 종료 후 기존 공격을 곧바로 재개하는 경로도 Stop·Recall과 충돌할 수 있다. 따라서 명령 정책, 단일 실행기 수명, 이동·표적·시전 순으로 검증한다.

### 2. 저장소와 환경 기준선

| 항목 | 확인한 근거 | 적용 범위 |
|---|---|---|
| 브랜치 | 조사 시작 시 `git status --short --branch`는 `main...origin/main`, 변경 항목 없음 | 로컬 기준선. 원격 재조회는 수행하지 않음 |
| 엔진 | [uproject](../../BornToEndure.uproject)의 EngineAssociation 5.8. 설치본 `D:/EpicGames/UE_5.8/Engine/Build/Build.version`은 5.8.4, CL 58902052 | Saved/Logs/BornToEndure_2.log에도 같은 에디터 시작 버전. 조사 시 프로세스 목록에서 실행 중 UnrealEditor를 확인하지 못함 |
| 모듈 | [Build.cs](../../Source/BornToEndure/BornToEndure.Build.cs)에 AIModule, NavigationSystem, EnhancedInput, StateTreeModule, ImGui. uproject에 GameplayStateTree 활성화 | 플러그인 기술자는 StateTree를 의존하고 GameplayStateTreeModule을 제공. 게임 모듈이 AI용 컴포넌트를 직접 쓸 때 해당 모듈 의존성을 추가해야 함 |
| 설치 API | GameplayStateTreeModule의 `Components/StateTreeAIComponent.h`, `StateTreeComponent.h`: AI schema, SetStateTree, SetStartLogicAutomatically, StartLogic, StopLogic. StateTreeModule의 `StateTreeTaskBase.h`: EnterState, ExitState, Tick | 엔진 C++ 선언 확인. 프로젝트의 태스크 바인딩·에셋 컴파일은 P03에서 검증 |
| 이동·질의 | AIModule의 `AIController.h` MoveTo/OnMoveCompleted, `Navigation/PathFollowingComponent.h` OnRequestFinished, `EnvironmentQuery/EnvQueryManager.h` RunQuery/AbortQuery. NavigationSystem의 `NavigationSystem.h` ProjectPointToNavigation | EQS 런타임 API와 EnvironmentQueryEditor 과거 로드 기록 확인. Pet용 쿼리 에셋·실측 없음 |
| Editor 검사 | 이번 세션에 프로젝트 ue-mcp 호출 도구가 노출되지 않음. project/get_status, 도구 스키마 조회, 라이브 그래프·Details·PIE 조회 미실행 | 설치된 Bridge, 패키지 이름, 과거 로그는 라이브 연결 증거가 아니다. P00에서 연결되면 status → 관련 검색·describe → 읽기. 미연결 시 Editor에서 수동 확인 |

**에셋 증거의 깊이.** 다음은 디스크 경로와 패키지에 남은 이름을 읽은 결과다. 그래프 연결·활성 브랜치·BP 상속 기본값은 P00에서 에디터로 확인한다.

| 확인한 패키지 | 확인한 이름·경로 | 남은 확인 |
|---|---|---|
| `/Game/Data/DataTableRow/DT_Pet` | PetDataRow, DA_Pet_Test_01·02 | 행별 실제 데이터와 다른 참조자 |
| `/Game/Data/Pets/DA_Pet_Test_01`, `/Game/Data/Pets/DA_Pet_Test_02` | 양쪽 모두 /Game/AI/Pet/BT_Pet. 각각 DA_Skill_TestPowerShot, DA_Skill_TestHealingField | 현재 Details, 유효 거리·기본 스탯, 오버라이드 |
| `/Game/AI/Pet/BT_Pet`, `/Game/AI/Pet/BB_Pet` | BT에 BB_Pet, BTService_PetRadar, BTService_PetActiveSkill, BTTask_PetAttack, **BTTask_MoveTo**, BTTask_Wait, TargetEnemy, OwnerActor, bIsTooFar, bInAttackRange, MoveTargetLocation 이름 | 노드 순서·옵저버 중단·실제 키 타입·서비스 주기. 커스텀 MoveToAttackPosition의 실제 사용처는 미확인 |
| `/Game/Bluepinrts/BP_PetCompanionCharacter`, `/Game/AI/Pet/BP_PetCompanionAIController` | 앞 패키지에 BP 컨트롤러 경로, 뒤 패키지에 PetCompanionAIController와 BT_Pet. 네이티브 Character 기본값은 APetCompanionAIController | BP 부모·최종 AIControllerClass·CDO를 읽어 대조 |
| `/Game/Maps/PetTest` | DefaultEngine.ini의 EditorStartupMap. 패키지에 BP_EnemySpawnDirector, BP_EnemySpawner 이름 | 월드, GameMode, NavMesh 연속/단절 구역, 디버그 Actor, 자산 저장 상태 |
| `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, `/Game/EnhacedInput/IMC_UIInputMappingContext`, `/Game/UI/Main/WBP_PlayerHUDWidget` | 파일 존재. 현재 경로 철자 유지 | 입력 중복, UI 포커스, 네이티브 위젯 계약, 실제 BP 기본값 |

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

관련 증거는 [Manager](../../Source/BornToEndure/Component/PetManagerComponent.cpp), [Character](../../Source/BornToEndure/Character/Pet/PetCompanionCharacter.cpp), [AIController](../../Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp), [Radar](../../Source/BornToEndure/AI/Pet/BTService_PetRadar.cpp), [Combat](../../Source/BornToEndure/Component/PetCombatComponent.cpp), [기존 수명 테스트](../../Source/BornToEndure/Tests/PetLifecycleTests.cpp)에 있다. 별도 UPetManager는 단순 ActorComponent이고 PlayerCharacter가 생성하는 소유 관리자는 UPetManagerComponent다.

### 4. 요구사항 차이

| ID | 상태 | 현재 근거 → 필요한 동작 |
|---|---|---|
| R01 선택 | Partially Implemented | PetList·GUID·상세 선택 존재 → 고정 슬롯·개별/전체 명령·수신 결과 필요 |
| R02 Idle | Unverified | BT 패키지에 Wait 이름 존재 → 의미 있는 현재 위치 대기와 확장 가능한 진입/종료 검증 필요 |
| R03 Returning | Partially Implemented | 거리 키·자동 스킬 차단 존재 → 복귀 완료 반경, 시전 보호, 명시적 Recall과 재평가 필요 |
| R04 일반 전투 | Conflicting | 기존 Combat 발사 재사용 가능. Radar가 더 가까운 적으로 교체하고 접근점·실제 사거리 불일치 가능 |
| R05 스킬 | Partially Implemented | 자동 평가·세대·취소·쿨다운 존재 → Pet별 자동 설정, 수동 지시, 시전 중 최신 의도 및 모든 종료 분기 필요 |
| R06 Downed | Partially Implemented | 체력·이동·BT·전투 차단 구현 → 새 실행기, 명령 거부, 대기 의도까지 포함한 정리 필요 |
| R07 Stop | Missing | 전술을 유지한 자율 전투 허용 정책과 직접 명령 처리 규칙 필요 |
| R08 Free | Conflicting | Owner 기준 반환·탐지 → Owner와 거리에 무관한 Pet 중심 활동 필요 |
| R09 Follow | Partially Implemented | Owner 추적·거리 클램프 존재 → 경계 떨림 방지, 도달 가능 위치, 복수 슬롯 복귀 필요 |
| R10 Guard | Missing | 고정 지점·검증·경계 복귀·표식 수명 필요 |
| R11 Focus | Missing | AIController의 회전 SetFocus는 시각적 조준. 명시적 공격 명령·Guard 판정·실패 종료 필요 |
| R12 Reset/Recall | Missing | 기본 Follow 설정 초기화와 일시적 플레이어 복귀를 구분하는 계약 필요 |
| F01 Mounted | Missing | 보행 AI에서 플레이어 이동 권한으로 넘기는 수명 계약 필요 |
| F02 장치 | Partially Implemented | FCombatTargetRef와 피해 이벤트는 Actor 입력 지원. Combat과 일부 스킬은 ABaseEnemyCharacter 요구. 명시적 타격 가능 계약 필요 |
| F03 EQS | Unverified | 설치 API 확인. Pet에서 실행되는 질의·정확도·비용은 미확인 |

### 5. 실행 방식 비교

| 후보 | 전환·인터럽트·비동기 | 재사용·자산·검증 | 판단 |
|---|---|---|---|
| BT 개선 | BB 키와 데코레이터로 분기 가능. 시전 보호·명령 교체·잠재 이동의 옵저버 중단 순서를 트리 전체에서 맞춰야 함 | 기존 DA/BT 변경량이 작고 BT 디버거 활용. Guard·Focus·Mounted 조합 확대 시 BB와 행동 권한의 중복 위험 | 단기 유지 및 비교 기준 |
| StateTree + C++ 정책 | Idle·Returning·Chasing·Attacking·Casting의 진입/종료가 이동 요청·구독 수명과 대응. Downed는 즉시 외부 중지 | 신규 에셋·schema와 바인딩 비용. 정책은 월드 없는 테스트, 행동은 월드 테스트. 기존 Combat·데이터 재사용 | **선택**. 한 Pet당 한 실행기, C++에서만 명령 채택 |
| C++ 계층 상태 머신 | 수명·재진입을 직접 제어, 유닛 테스트 용이 | 디버그 이력·상태 전이·디자이너 편집 경로를 직접 유지. 현재 규모에서 엔진 기능과 겹침 | StateTree 단일 실행 증명이 실패할 때 재설계 후보 |
| BT와 StateTree 기능 분담 | 한 Pet에서 추적·공격을 양쪽에 나누면 MoveTo·중단·공격 재개 순서가 중복 | 기존 자산을 빨리 재사용하지만 두 디버거로 하나의 명령을 추적해야 함 | 같은 Pet의 동시 실행 제외. 서로 다른 Pet의 단계적 비교만 허용 |

EQS는 어느 실행 방식에서도 위치 제공자로 연결할 수 있다. Mounted도 실행기 교체보다 이동 권한 분리가 먼저다. 네 방식 간 성능 우열은 실측 전 미정이다.

### 6. 목표 구조

```mermaid
flowchart LR
  Input[Enhanced Input / HUD] --> M[PetManagerComponent: 슬롯 선택·배분]
  M --> P[PetCompanionCharacter: 수신·의도·생존]
  P --> C[PetCompanionAIController: 현재 Pawn에서 재평가]
  C --> S[StateTree: 행동 진입·종료]
  S --> N[Controller: 이동 요청과 결과]
  S --> B[PetCombatComponent: 발사·시전]
  B -->|시전 종료| C
  N -->|이동 완료| C
  P -->|Downed| C
```

StateTree의 Root 아래 Alive/Autonomous에 Idle, Returning, Chasing, Attacking, Casting을 둔다. Alive는 실행 전제다. Downed이면 바깥에서 즉시 중단한다. Mounted 및 Interacting은 미래 확장 위치다. 정책이 현재 사실에서 **다음 행동**을 산출하고 Tree가 실행한다. 현재 행동 표시는 활성 leaf에서 파생한다. Combat 시전 기록이 있으면 Casting 외 행동은 시작할 수 없다. 일반 의도 입력·이동 완료·대상 상실·시전 종료·경계 점검이 재평가 계기다. 한 호출 안의 여러 이벤트는 합쳐 처리하고 즉시 완료되는 스킬의 재귀 시전을 막는다.

### 7. 데이터 소유권과 접근

| 데이터 | 단일 변경 권한·수명 | 소비자·표현 |
|---|---|---|
| 네 슬롯·선택 | Player의 Manager. 슬롯 번호와 InstanceId 연결, 소유 원본 PetList 유지. 선택은 현재 소유 세대에만 유효 | 입력·HUD·ImGui는 조회/요청. 상점·보상·검사용 선택과 별도 |
| LifeState / HP | Character::EnterDowned / StatComponent. Pet 생성~소멸 | 명령 및 실행기는 IsPetReady/IsPetAlive 사용. Downed를 Tree/BB에 독립 저장하지 않음 |
| Tactic·Stop·AutoSkill·Guard 위치·활성/대기 지시 | Character에 값 구조체 하나. 기본 Follow, 전투 허용, 자동 스킬 켬. Manager가 수신자에게 요청. Controller 교체 후에도 설정 유지 | 검증된 읽기 전용 뷰. Marker는 위치의 표시물 |
| ControlMode | Character가 이동 소유자를 정함. 현재 Autonomous 고정, Mounted 전환은 미래 | AI 이동 진입점은 권한을 검사. Player 소유와 활동 Anchor를 분리 |
| 현재 행동·경로·탐지 후보 | Controller가 소유한 StateTree의 실행 상태와 요청 기록, Possess 구간에만 유효. 자동 추적 후보는 세대 포함 참조 | Tree는 실행 중인 이동/공격만 소유. 디버그 스냅샷은 복사본. Focus 표적은 직접 명령의 payload에서 파생 |
| 공격·시전·사거리 | Combat이 발사 대상과 타이머, ActiveSkillCast, 쿨다운, 장착·스킬 효과 lease 소유. Stat 최종 AttackRange·무기/스킬 DA의 기존 수치 사용 | 후보와 발사를 구분. 발사 허가는 세대가 붙은 행동에만 유효. 같은 공격의 세대를 발사 시 새로 얻지 않음 |
| 조정값 | PetBaseDataAsset에 AI 설정 값 구조체 추가 제안. 거리 cm, 시간 초. 탐지·선호 거리 비율, 전술 반경, 복귀 완료/시작, 재경로·검사 주기, 대형 간격, 제한된 재시도 | 유한값, 양수 주기, 0 < 완료 < 시작 ≤ 활동 반경, 대형 오프셋 < 완료 반경, 선호 공격 거리 ≤ 최종 사거리. 정확한 튜닝값은 P00 에셋 읽기와 P04 실측에서 확정. 장착으로 바뀌는 사거리를 DA에 복제하지 않음 |

### 8. 명령, 상태 전이, 경계 판정

**수신 계약(제안).** 요청은 일련번호, 종류, 수신 대상 슬롯/GUID 스냅샷, 필요 시 FCombatTargetRef 또는 유한한 월드 좌표를 담는다. 설정은 SetTactic(Follow/Free/Guard), SetCombatEnabled, SetAutoSkill, Reset. 직접 지시는 Focus, Recall, UseSkill. 입력 시 전술·Stop·스킬 정책은 토글을 절대값으로 변환한다. 전체 명령에서 Pet마다 반대로 토글되지 않게 한다. Manager는 슬롯 순서로 독립 호출하며 방송 재진입 후 다음 수신자의 소유·월드·생존을 재검사한다.

| 수신/실행 | 판정 |
|---|---|
| 공통 | 권한·소유·GUID·월드·Ready·Alive → 종류/payload → 해당 행동의 전제 순. 빈 개별 슬롯·전체 빈 선택은 NoRecipient. 제거된 수신자 Gone, Downed, NotReady, NoAuthority, InvalidTarget, InvalidAnchor, Cooldown, NoSkill, OutOfRange, Unreachable 등을 구별 |
| 결과 수명 | Accepted는 설정 적용 또는 실행 책임 인수, Deferred는 보류 슬롯 채택, Rejected는 변경 없음. 이후 Completed/Failed/Cancelled/Superseded를 원래 일련번호에 연결. 전체는 수신자별 결과를 모두 반환. 이전 결과를 성공으로 덮지 않음 |
| 설정의 보류 | 시전 중 전술·전투 허용·자동 설정은 필드별 최신 값 유지. Guard 위치는 전술과 원자적으로 교체. 유효성은 수신 때와 적용 때 검사. 실패 시 마지막 유효 설정 유지 |
| 직접 지시의 보류 | Focus와 Recall은 서로 교체하는 이동·표적 지시 한 칸. 수동 UseSkill은 별도 한 칸, 연타는 최신 한 건. 새 명령이 무효면 기존 명령을 보존. 수동 지시는 일회성이며 쿨다운 만료까지 자동 예약하지 않음 |
| Reset과 순서 | Reset 수신 시 이전 설정 변경·직접/수동 대기와 활성 Focus/Recall의 **후속 의도**를 무효화. 진행 중 시전만 끝까지 허용. 이후 더 새 명령은 정상 보존. 적용 시 Follow·전투 허용, Guard 위치와 표식 제거. AutoSkill은 개인 설정을 유지하고 Reset 뒤 명시 변경은 적용 |

**충돌별 결정.** 아래에서 ‘제안’은 사양이 선택을 남긴 동작이며 §12의 확인 대상이다.

| 조건 | 실행·종료 규칙 |
|---|---|
| Downed/제거 중 시전·단체 명령 | 생존·종료 게이트가 우선. 의도/이동 세대 무효화, 시전 강제 취소, 표적·공격·경로·대기·표식 해제. 생존 Pet만 단체 명령 수행. 동기 종료 통지에도 행동 재개 금지 |
| 시전 중 Stop/Focus/Recall/전술 변경 | 이미 시작한 시전 유지. 유효한 입력을 위 슬롯으로 합친다. 완료/실패에서 기존 타이머 재개 전 최신 정책, 직접 지시, 수동 요청을 다시 평가. 명령마다 결과 기록 |
| Stop과 전술 | Stop을 독립 전술로 두면 이전 전술·Anchor 복원이 필요. 전투 허용 플래그로 두면 Follow는 거리 추적·복귀, Guard는 지점 유지·복귀, Free는 현재 위치 Idle. Stop은 탐색·자동 스킬·자율 사격을 종료 |
| Stop과 직접 지시 (제안) | Stop 발령은 그보다 오래된 Focus와 대기 수동 사용을 취소, Recall은 유지. 이후 명시 Focus/UseSkill은 해당 행동만 허용. Focus 종료 후 Stop 유지. 시전 중에도 입력 순번으로 동일하게 처리 |
| 강제 복귀 중 Focus/UseSkill (제안) | 복귀 중 새 공격·스킬 시작 금지. 최신 Focus/수동 1건씩 도착까지 보류. 새 Recall은 이전 Focus를 교체. 취소·실패·기한 만료 시 보류 결과를 종료. 도착 시 표적·사거리·쿨다운 재검사. 경계 밖이라는 이유만으로 활성 Recall을 무시하지 않음 |
| Follow 중 Focus | 복귀 전 채택한 명시적 Focus는 그 표적에 한해 Follow 경계를 일시 해제(제안). Focus 완료·취소·실패 후 즉시 원래 경계 재평가. Free는 경계 없음 |
| Guard 중 Focus | Guard 안에서 실제로 공격할 수 있는지 먼저 판정. 가능하면 Guard 유지. 완결된 검사에서 불가능하면 Follow로 변경하고 표식 해제 후 Focus. 완료 후에도 Follow. Nav 데이터 준비 중 등 판정 불명은 보류 후 제한 시간에 실패, 임의 전술 변경 금지 |
| Focus 중 스킬 (제안) | 일반 공격 표적은 Focus 고정. 자동 스킬은 AutoSkill 및 전투 허용이 켜져야 하며 Enemy형이면 같은 표적만 평가. Self형은 기존 자격 검사. 유효한 수동 요청은 다음 일반 공격보다 먼저 1회 평가. 시전 중 Focus 의도는 유지하고 종료 뒤 세대 재검사 |
| Focus 표적 사망·Destroy·풀 반환·경로 실패 | 세대 불일치 즉시 종료. 이미 달성한 공격 목표의 적 사망은 Completed, 소멸/재사용은 TargetLost, 경로 후보 소진은 Unreachable. 재출현한 같은 Actor를 재지정하지 않음. 경계와 Stop을 다시 평가 |
| Recall/전술 변경 (제안) | Recall은 현재 Focus를 대체하고 Player Anchor로 한 번 복귀. Guard 위치·전술·Stop·AutoSkill 보존. 도착 후 Guard면 원래 지점으로 복귀. 일반 전술 변경은 이전 직접 이동 지시를 취소하고 새 Anchor로 재평가. 새 설정이 무효면 기존 상태 유지 |
| Guard 표식·위치 소실 | 신규 지정은 투영·경로 검증 실패 시 기존 Guard 유지. 표식은 저장 좌표의 뷰이므로 소멸만으로 전술 변경 금지. 유효 좌표 자체를 복구할 수 없으면 시간 제한 후 Follow 전환·원인 기록(제안) |
| Mounted (미래) | AI 이동 즉시 중지, 인접 Focus/공격 및 조건 충족 스킬만 허용. 이동이 필요한 지시는 MovementOwnedByPlayer로 거절. 하차 시 재소유·세대 갱신 후 전술 재평가. Downed는 탑승 해제·강제 종료 우선 |

**보류 해제 순서.** 종료/Downed → 현재 시전 확인 → 순번대로 합쳐 둔 설정과 유효 직접 지시 확정 → 활성 강제 복귀 마무리 → 다음 행동 결정 순이다. Recall이 채택되면 이동부터 실행한다. 복귀 중 도착 이후용 Focus는 복귀 자체의 핸들과 별도로 보관한다. Focus가 채택되면 표적을 먼저 확정하고 수동 스킬 한 건을 그 대상/자기 자신에 대해 검사한다. 적격이면 시전, 거절이면 사유를 기록하고 Focus를 계속한다. 자율 상태는 경계 복귀 필요 여부 → 유지/획득한 후보 또는 Self 스킬에 필요한 아군 조건 → 허용된 자동 스킬 → 일반 공격·접근 → Idle 순으로 평가한다. 적 없는 회복 스킬도 평가할 수 있다. 전술 변경으로 먼저 시작된 강제 복귀의 근거가 사라지면 옛 요청을 취소하고 새 Anchor에서 재평가한다. 동일 틱의 완료·명령이 겹치면 생명 세대를 먼저 검사하고 다음 행동 진입 직전까지 수신한 순번을 적용한다.

**복귀와 공격 지점.** Follow의 Anchor는 이동하는 FollowPawn, Guard는 고정된 투영 좌표, Free는 없음. Recall만 현재 전술에 임시 Player Anchor를 씌운다. 수평 활동 거리를 사용하되 다른 층은 Nav 연결을 검사한다. 시작 반경 초과에서 복귀, 완료 반경 안과 유효 경로 도착에서 종료. 슬롯별 서로 다른 상대 오프셋을 투영하고, 막히면 같은 경계 안의 다음 후보를 검사한다. 이동하는 Anchor는 이동량·재요청 주기 기준을 모두 만족할 때 갱신한다. 도착 반경을 벗어난 부분 경로의 끝은 성공으로 처리하지 않는다.

**Guard의 공격 가능 판정.** 현재 위치, 적 둘레의 선호 거리·공격 거리 내 후보, 경계와 공격 가능 영역의 교차점, 필요한 인접 Nav 후보 순으로 검사한다. 투영 **후** Anchor 거리·최종 무기 사거리·높이/무기별 시야·완전 경로를 검사한다. Guard 자율 이동은 경로 구간도 경계 안에 있어야 한다. 목표가 경계 밖이어도 내부 사격점이 있으면 Guard 유지. 제한 후보가 장애물 때문에 모두 실패했으나 탐색이 불완전하면 ‘불명’이다. 남은 허용 Nav 영역 검사 또는 제한 시간 실패로 종료한다. 한 후보의 실패를 전체 불가로 승격하지 않는다.

**비동기 소유권.** Actor 소유 컴포넌트·실행 에셋은 반영된 강참조, 외부 수신자·Player·표적은 약참조와 식별자를 사용한다. 이동은 Possess 세대 + 행동 세대 + FAIRequestID, 스킬은 기존 ActiveSkillCastGeneration, 미래 EQS는 질의 ID + 동일 행동 세대로 식별한다. 유효성 변경 시 **먼저** 세대를 올리고 핸들을 분리한 뒤 Abort/Stop한다. 이전 Abort 콜백이 다음 행동을 끝내지 못하게 한다. 소유 해제·EndPlay에서 자신이 건 타이머·델리게이트만 해제한다. 이미 발사된 탄환/이미 생성된 효과는 기존 수명 계약을 따른다.

### 9. 호환성과 이행

BT 전용 DA를 기본값으로 읽는다. 신규 시험 DA만 명시적으로 StateTree 실행을 선택한다. 로드 시 지정한 실행기에 필요한 자산만 요청하고 완료 시 같은 선택인지 재검증한다. 잘못된 새 자산은 원인을 남기고 등록을 취소한다. 자동으로 BT까지 시작하면 초기화 오류와 중복 실행이 가려진다. 새 기능 미지원 BT Pet에는 UnsupportedExecutor를 반환한다. 혼합 편성 중에도 다른 Pet 수신은 계속한다.

기존 GetPetList/GetActivePet, Stat 공급자, Item 거래, 무기 교체, 시너지, 상태이상, 스킬 override와 DA/DT 행 ID를 유지한다. 신규 상태는 별도 타입에 추가한다. 이미 직렬화된 enum 순서를 바꾸지 않는다. P09까지 기존 BT 경로와 테스트용 DA를 보존한다. 참조 정리와 재저장이 불가능한 공개 필드·네이티브 클래스는 deprecated로 유지한다. 이름 이전이 실제로 필요한 경우만 Core Redirects와 저장 자산 재로드를 별도 승인 대상으로 삼는다.

### 10. 탐지와 성능

| 후보 | 적용 판단 |
|---|---|
| ObjectType Overlap | 초기 선택. Pet 위치에서 설정 주기로 Enemy 채널을 조회, 같은 Actor 중복 제거. 적격·거리·세대 확인 후 가장 가까운 후보, 동률은 안정적인 식별 순서. 유효 표적은 유지. Stop·Casting·Returning 중 신규 탐색 없음 |
| Player 캐시 / 기존 Registry | EnemyDetector 캐시는 Player 주변만 포괄. EnemySpawnDirector의 설정/스폰 지점 목록은 활성 적 위치 인덱스가 아니다. 프로젝트 범위에서 권위 있는 공간 레지스트리 미확인. 공유 캐시는 범위·최신성이 증명될 때만 후속 최적화 |
| Overlap Component | Character에 DetectionSphere 존재. 지속 Overlap은 4마리의 진입·이탈, 풀 재활성·충돌 변경까지 처리해야 함. 에셋/BP 참조 확인 전 기존 Sphere 삭제 금지 |
| AI Perception | 시야·청각·인식 기억이 요구될 때 후보. 현재는 단순 범위 감지이며 감각 설정·자극 수명 비용 추가 |
| EQS / 공간 분할 | EQS는 위치 후보 품질 개선용. 전수 탐지를 대체하는 매틱 쿼리는 채택하지 않음. 공간 분할은 밀집 월드에서 범위 조회가 측정 병목일 때 재검토 |

SpawnEnemyDataRow의 MaxAliveEnemies C++ 기본값은 50이며 실제 웨이브 밀도는 미확인이다. Pet 1/4마리, 적 없음/실제 웨이브/밀집 재현으로 입력 분포를 고정하고 탐지 횟수·고유 후보 수·표적 전환·경로 재요청·프레임별 AI 시간 중앙값/p95를 기록한다. 위상 분산, 실패 대상의 짧은 재시도 유예, 목표가 유효한 동안 재획득 생략부터 적용한다. 수치 목표는 P00 기준선 후 확정한다.

### 11. 확장 경계

- **F01 Mounted** — 장착 가능 여부는 Pet별 데이터, 제어권은 Character. 승하차 어댑터는 이동 시작·중지 경계에 붙인다. 소유자가 타고 있어도 소유 Manager·HP·시전은 Pet에서 유지한다. 실제 탑승, 입력 전환, 애니메이션은 별도 프로젝트다.
- **F02 장치** — 자동 후보는 준비된 Enemy로 제한한다. 미래 명시 Focus 자격은 피해 가능 Actor의 opt-in과 기존 FCombatTargetRef/TakeDamage 계약으로 연결한다. IsCurrent만으로 모든 피해 가능 Actor를 장치로 간주하지 않는다. Weapon 적중·호밍·상태이상·Enemy 전용 스킬 별 호환성부터 확인한다. IInteractable의 일반 상호작용은 별도 경로다.
- **F03 EQS** — 동일한 위치 요청/검증/취소 계약의 후보 공급자만 교체한다. 원거리 시야, 근거리 접근, 대형 겹침, 위험 지역, 지원·광역 효율이 단순 후보에서 실패하는 재현 장면을 먼저 만든다. 비동기 결과도 동일한 최종 경계·세대 검사를 거친다. Pet별 활성 설정·가중치는 검증된 사용처가 생길 때 추가한다.

### 12. 위험과 사용자 결정

| 결정 시점 | 제안하는 기본값 | 선택이 미치는 영향 |
|---|---|---|
| P01 전 | Stop 이후 명시 Focus/UseSkill 허용. Reset은 AutoSkill 유지. Recall은 일회성으로 Guard 복원 | 전투 중 버튼 의미, 테스트의 기대값 |
| P01 전 | 시전 중 필드별 최신 설정 + 마지막 Focus/Recall + 수동 스킬 1건. 강제 복귀 중 수동·Focus는 도착까지 보류. 만료 시간은 데이터화 | 오래된 입력 실행 억제. 후속 명령과 취소 사유 표시 |
| P04/P07 전 | 이미 시작된 복귀 우선. 그 밖의 Follow Focus는 경계 해제. Guard 내부 도달 가능 사격점이 없다고 확인된 경우만 Follow로 변경 | 플레이어와 멀리 떨어질 수 있는 조건, 벽 뒤 표적 처리 |
| P02/P08 전 | 안정 슬롯 1–4, 제거 후 빈자리 재사용, 신규 Pet 자동 선택은 첫 유효 Pet만. 전체 선택 키 0 제안. 게임 입력은 조준점 기반 Guard/Focus, 상세·상점 UI에서는 억제 | 슬롯 이동, 키 충돌, UI 포커스. P00에서 현재 키 매핑 확인 후 확정 |
| P03/P09 전 | 시험 DA에서 단일 Brain 실행 증명 후 기존 DA 이행. 디자이너가 사용하는 BT·BP 참조가 남으면 legacy 보존 | 참조 잔존, 회귀와 롤백 가능성. 시전/명령 동작이 승인되기 전 운영 DA 전환 금지 |

## Part II. 단계별 실행 계획

표의 C++ 경로 기준은 `Source/BornToEndure/`다. `.h/.cpp`는 같은 디렉터리의 두 파일, `/Game`은 콘텐츠 루트다. 기존 파일에 제안하는 새 심볼과 모든 신규 파일·에셋을 Proposed로 표시한다. 각 단계는 앞 단계 결과와 해당 단계의 표를 입력으로 사용한다.

**공통 검증 절차.** 후속 세션에서 에디터 종료 후 UHT/UBT, 에디터에서 지정 테스트와 에셋 컴파일, 필요 시 실제 NavMesh가 있는 월드에서 Functional/PIE를 차례로 확인한다. 다음은 설치 경로와 타깃·기존 테스트 이름을 확인한 **실행 후보**다. 이 문서 작성 중에는 빌드·게임 테스트를 실행하지 않았다.

```powershell
$engineRoot = 'D:/EpicGames/UE_5.8/Engine'
$projectFile = 'D:/UnrealEngineProject/BornToEndure/BornToEndure.uproject'
& "$engineRoot/Build/BatchFiles/Build.bat" BornToEndureEditor Win64 Development "-Project=$projectFile" -WaitMutex -NoHotReloadFromIDE
& "$engineRoot/Binaries/Win64/UnrealEditor-Cmd.exe" $projectFile -unattended -nop4 -nosplash '-ExecCmds=Automation RunTests BornToEndure.Pet.P01.Lifecycle' '-TestExit=Automation Test Queue Empty' -log
```

각 실행에서 빌드 종료 코드, 테스트 발견 수, 개별 이름·성공/실패, assertion/error, 종료 원인과 로그 경로를 대조한다. 필터가 0건이거나 타임아웃이면 통과로 기록할 수 없다. 자동 테스트는 격리된 GameInstance/World·AI·필요한 Nav와 장비를 준비하고, 생성한 Actor·위임·타이머·월드·풀 사용권을 성공/실패 모두에서 회수한다. 비동기 검사는 조건/이벤트 + 명시한 시간 제한으로 결정한다. 시간 제한은 시나리오 데이터에 두고 실패 시 Pet GUID·요청 ID·활성 leaf·마지막 사유를 남긴다. 반복 간 공유 World는 사용하지 않는다.

#### P00 — 기준선과 시험 환경 확보

**Status:** PLANNED

**Objective**　기존 Pet의 정상·실패 동작과 자산 참조를 기록해 이후 변경의 비교 기준을 만든다.

**Requirements**　R01–R12 기준선, F01–F03 환경

**Prerequisites**　현재 기준 커밋, 전용 시험 에디터 세션과 사용자 승인.

**Current Implementation**　PetTest와 PetAITest_BP_CPP가 존재한다. PetLifecycleTests는 격리 월드, 실제 DA·테스트용 무기, BT와 BB OwnerActor를 검사한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Keep | Tests/PetLifecycleTests.cpp, Tests/PetHealthTests.cpp, Tests/PetActiveSkillTests.cpp | FPetLifecycleTest 등 | 기존 필터를 실행하고 assertion별 결과 수집 | 시작·Downed·스킬 기준선 |
| Keep | /Game/Maps/PetTest, /Game/AI/Pet/BT_Pet, /Game/AI/Pet/BB_Pet | BT·BB·NavMesh | Editor에서 노드·키·기본값·배치 확인 | 실제 설정 확정 |
| Modify | Docs/Plans/PetAIRework.md (저장소 루트 기준) | Progress Record | 해당 단계 승인 후 기준선·판정·실측을 기록 | 다음 단계 입력 |

**Implementation Details**

- DT_Pet에서 각 DA→실행 트리→BB→태스크를 따라간다. 양쪽 시험 DA, BP 컨트롤러, Blueprint 전용 성능 시험 에셋, BP와 C++ 태스크 참조를 Reference Viewer·Find References에서 기록한다.
- BT Debugger로 Owner 지연 공급, 타깃 교체, 경계 왕복, 시전 중 복귀를 관찰한다. 발견한 문제는 현재 관찰값으로 남긴다. 조작 가능한 Pet 수, 키 충돌, 실제 Nav 불연속·시야 벽, 스폰 웨이브의 활성 적 수와 기준 프레임을 기록한다.

**Editor and Asset Tasks**　§2 목록의 실제 BP parent, 최종 AIControllerClass, IMC 키·입력 모드, Radar 거리·주기, 스킬 종류별 CastSeconds·CastRange를 판독한다. ue-mcp 지원 여부는 라이브 describe로 확인. 판독이 막히면 미확인 필드와 영향을 명시한다.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T00a | 기준 수명 회귀 | 에디터 종료·깨끗한 기준선 | UBT 후 P01.Lifecycle/P04.Health/ActiveSkill.Definition 실행 | 각 결과와 로그 매핑, 실패 재현·분류 | Automation |
| T00b | 기존 월드 비교 | PetTest에 Nav·시험 적·정상 Pet | 추적·공격·시전·Downed·제거를 관찰 | 현재 경로·거리·입력 설정 및 회귀 비교 장면 확보 | PIE/자산 감사 |

**Acceptance Criteria**　대표 DA 두 개의 실행 경로와 BB 계약, PetTest 시험 조건, 기능별 기준 결과가 기록됨. 기준선 실패는 재현 절차와 별도 처리 결정 필요.

**Build and Validation**　공통 빌드와 기존 BornToEndure.Pet 그룹 실행. 실패와 미실행을 구별하고 화면 관찰과 자동 assertion을 분리.

**Compatibility and Risks**　패키지 이름만 보고 노드 연결·실제 기본값을 단정하면 잘못된 대상을 교체할 수 있다.

**Rollback Boundary**　감사 기록만 되돌린다. 자산 변경 없음.

**Non-Goals**　기존 실패의 즉석 수정, 플레이 밸런스 조정.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: P01 정책 선택과 P03 에셋 판독 권한·기준선 증거 확보.

#### P01 — 명령의 수락·보류·교체 계약

**Status:** PLANNED

**Objective**　월드 없이 명령 충돌과 완료 사유를 판정한다.

**Requirements**　R01, R03, R05–R12, F01 권한 계약

**Prerequisites**　P00, §12 명령 의미 확인.

**Current Implementation**　생존·HP·시전은 이미 구현되어 있다. 현재 전투 UI 선택이나 BB에는 독립적인 전술/직접 명령 계약이 없다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Add | Proposed AI/Pet/PetCommandPolicy.h/.cpp | FPetCommand, FPetCommandResult, FPetCommandState, ReducePetCommand (Proposed) | 명령·검증된 환경 입력을 받아 상태 변경과 실행 제안 반환 | 단일·전체 공통 정책 |
| Add | Proposed Tests/PetCommandPolicyTests.cpp | 명령 조합 표 (Proposed) | 입력 순번과 결과 이력을 고정해 §8 충돌표 검사 | 재진입 없는 순수 판정 |

**Implementation Details**

- 입력은 불변 사실(Alive·Ready·이동 권한·시전·복귀·표적/지점 자격), 현재 의도, 명령 한 건. 출력은 새 의도, 수신 결과, 취소/교체된 이전 순번. UObject 탐색·이동·발사는 이 함수 밖이다.
- 전술/Guard점·Stop·AutoSkill 필드별 마지막 쓰기, Focus/Recall 한 칸, UseSkill 한 칸을 둔다. Reset은 자기보다 오래된 의도를 지우는 순서 경계다. 중복 전송은 같은 수신자·순번의 직전 결과를 재사용하고 효과를 두 번 시작하지 않는다.
- 시전 중 수동 요청은 자산·대상 형식이 유효할 때만 보류하고, 실제 쿨다운/대상/사용 조건은 실행 직전 재판정한다. 만료/대상 소실은 해당 요청만 종료. 가짜 시계로 만료 경계 검증.

**Editor and Asset Tasks**　에셋 작업 없음. 기준 선택은 §12의 승인 결과를 테스트 기대값에 반영.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T01a | 시전 중 연속 지시 | Alive·Casting, Follow | Guard→Stop→Focus A→Recall→UseSkill 두 번→완료 | Guard·Stop 유지, Recall·마지막 스킬만 남고 이전 요청은 Superseded | Automation |
| T01b | Reset·거부·우선권 | AutoSkill 꺼짐·Guard·Focus·Stop | 시전 중 Reset→새 Focus, Downed 전후 발령 | Reset 이후 지시만 유효, Downed는 전부 거부·대기 없음 | Automation |
| T01c | 잘못된 payload와 만료 | 유효 대기 1건·가짜 시계 | NaN 위치·소실 표적·중복 순번·기한 경과 입력 | 무효 요청은 기존 유효 의도 보존, 만료·중복 결과 구분 | Automation |
| T01m | 미래 탑승 권한 계약 | 실제 탑승 없이 정책 입력을 Player 이동 권한으로 설정 | 사거리 안/밖 Focus, Recall, 수동 스킬, Downed를 평가 | 사거리 안 명시 행동만 허용, AI 이동 제안 0, Downed는 전부 거부 | Automation |

**Acceptance Criteria**　§8의 명령 순서 조합에서 수신/종료 결과가 유일하고 중복 실행 0건.

**Build and Validation**　공통 UBT + 신규 정책 테스트. 예외 조합은 파라미터별 결과를 보고.

**Compatibility and Risks**　기존 gameplay 진입점에는 연결하지 않는다. 정책 변경은 이후 사용자 조작 의미를 바꾼다.

**Rollback Boundary**　새 정책·테스트 파일만 회수 가능.

**Non-Goals**　키 바인딩·탐색·StateTree 에셋.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 정책 결정표 승인·T01a–c 통과 후 P02.

#### P02 — 고정 슬롯과 단체 배분

**Status:** PLANNED

**Objective**　최대 네 Pet에 안정 슬롯을 할당하고 유효한 수신자만 명령 처리한다.

**Requirements**　R01, R06

**Prerequisites**　P01. 최대 네 마리 규칙과 최초 선택 방식 확정.

**Current Implementation**　PetList.RemoveSingle은 인덱스를 이동시킨다. 비동기 생성·동기 생성·외부 Destroy·Added 방송 중 제거 진입이 모두 있다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetManagerComponent.h/.cpp | SpawnAndAddPet, RequestSpawnAndAddPet, CompletePendingPetSpawn, SpawnPreparedPet, RemovePet, HandlePetDestroyed, EndPlay | 요청 슬롯 예약·커밋·회수와 선택/배분 API 추가 | 비동기 중복·슬롯 밀림 방지 |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp | ReceivePetCommand (Proposed), EnterDowned, EndPlay | 의도 보관 및 정책 호출, 종료 시 대기 결과 확정 | Controller 수명과 분리 |
| Add | Proposed Tests/PetCommandDispatchTests.cpp | 슬롯·수신 결과 (Proposed) | 실제 Manager와 시험 수신자 계약 검증 | 목록·UI 회귀 방지 |

**Implementation Details**

- Manager의 네 슬롯은 소유 배열로 추가 중복 소유하지 않는다. 빈자리/RequestId 예약/등록 GUID를 구분한다. 동기·비동기 모두 가장 낮은 빈 슬롯을 생성 전에 예약하고 lease 실패·취소·종료·AI 실패에서 같은 예약만 반환한다. 등록은 Added 방송 전에 확정한다.
- 개별 선택은 슬롯 하나, 전체 선택은 명령 발령 시 점유 슬롯 스냅샷. 제거 때 해당 GUID만 해제한다. 마지막 선택 소멸 시 빈 선택, 뒤늦은 재등록에 과거 명령 전달 금지. Destroy 실패 시 원래 슬롯과 선택을 복구한다.
- DispatchSelected(명령) → 슬롯별 GUID 재확인 → ReceivePetCommand → 결과 배열. Downed와 Gone, 미지원 BT를 구별한다. P03 전 실제 BT 수신자는 행동 명령을 UnsupportedExecutor로 응답. 혼합 성공은 시험 수신자로 먼저 검증하고 P08에서 실물 확인.

**Editor and Asset Tasks**　기존 선택 위젯·레벨업/상점 선택 계약 유지. 새 IMC는 P08에서 연결.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T02a | 슬롯 안정·경합 | 동시 비동기 4건, 추가 동기 1건 | 역순 완료·2번 실패→빈자리 재요청→제거/재등록 | 5번째는 Full, 1·3·4 번호 불변, 다른 GUID로 낡은 명령 0건 | World Automation |
| T02b | 부분 성공·재진입 | 4개 수신자, 1 Downed, 통지 중 다른 1개 제거 | 개별/전체 동일 입력 호출, 제거 실패도 모의 | 결과는 슬롯/GUID별, 나머지 정상 처리, 실패 삭제 시 같은 슬롯 복구 | Automation |
| T02c | 호환 조회 | 기존 BT Pet과 상세·상점 수신자 | 목록/첫 Pet 조회, 명령 발령, 제거 | 기존 조회·Added/Removed 횟수 유지, 미지원 별도 반환 | World Automation |

**Acceptance Criteria**　점유+예약 ≤4, 중복 GUID 0개, 모든 수신자에 일치하는 결과 1건. 기존 소유·인벤토리 회귀 통과.

**Build and Validation**　UHT/UBT, 신규 배분 테스트, P01.Lifecycle/P02.ItemTransaction 재실행.

**Compatibility and Risks**　기존 디버그 대량 소환도 4마리 상한을 받는다. 실험용 추가 소환이 필요한지 P00에서 확인.

**Rollback Boundary**　슬롯 예약과 명령 수신만 제거. 기존 PetList, 행 ID·소유 Actor 보존.

**Non-Goals**　전투 AI 교체, 멀티플레이 RPC 추가.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 비동기 실패·외부 제거 확인 후 시험 Pet 연결.

#### P03 — 시험 Pet의 단일 StateTree 실행과 Idle

**Status:** PLANNED

**Objective**　시험 Pet 한 마리에서 준비 완료 후 실행·강제 종료·재소유의 단일성을 증명한다.

**Requirements**　R02, R06, F01 수명

**Prerequisites**　P02, 시험 에셋과 BT 참조 목록 확보.

**Current Implementation**　Manager 선로딩과 Character 검증이 모두 BehaviorTree/BB를 필수로 요구. AIController::RunBehaviorTree와 기존 시험이 BT/BB 존재를 가정한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | BornToEndure.Build.cs | PrivateDependencyModuleNames | GameplayStateTreeModule 명시, 공개 헤더에는 전방 선언 사용 | 설치 엔진 AI 컴포넌트 링크 |
| Modify | Data/PetBaseDataAsset.h | BehaviorTree, AI 실행 선택·StateTree soft reference (Proposed) | 기존 직렬화 기본 BT, 새 명시 선택만 StateTree | DA 단위 롤백 |
| Modify | Component/PetManagerComponent.cpp, Character/Pet/PetCompanionCharacter.cpp | RequestSpawnAndAddPet, CompletePendingPetSpawn, TryInitializePet, SetFollowOwner | 동기·비동기에서 선택된 한 실행기 자산만 로드·재검증 | 새 Pet가 BT 누락으로 거절되는 문제 방지 |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp | TryStartPetAI, SetPlayerTarget, SetAndRunBehaviorTree, StopForDowned, OnPossess, OnUnPossess | 선택 실행기만 생성·시작·정지, Possess 세대 관리 | 기본 Brain 자동 선택/시작 방지 |
| Add | Proposed AI/Pet/PetStateTreeTasks.h/.cpp | Idle 태스크와 행동 재평가 연결 (Proposed) | 현재 위치 대기, 종료 시 자기 구독 해제 | Idle 확장 위치 |
| Add | Proposed /Game/AI/Pet/ST_PetCommand, Proposed /Game/Data/Pets/DA_Pet_AI_Pilot | AI schema, 시험용 DA | Idle leaf 구성, 시험 DA만 ST 선택 | 운영 참조와 분리 |
| Modify | Tests/PetLifecycleTests.cpp | FPetLifecycleTest | 기존 BT 사례 유지, ST 시험 DA 별도 생성/종료 사례 추가 | 이중 실행 검출 |
| Add | Proposed Tests/PetAIWorldScenario.h/.cpp | APetAIWorldScenario (Proposed) | 준비·발령·조건 관찰·기한·정리·결과 반환, BP 호출 가능 | Automation·Functional·ImGui의 공통 판정 |
| Add | Proposed /Game/Tests/PetAI/BP_FT_PetCommands, Proposed /Game/Tests/PetAI/L_PetCommands | AFunctionalTest 기반 BP와 격리 월드 | 단일 실행기 사례부터 공통 러너 구동 | P04 이후 월드 시험 진입점 |

**Implementation Details**

- 엔진 AAIController는 Brain을 검색하고 RunBehaviorTree는 BTComp를 BrainComponent로 채택한다. 기존 BT Pet에는 ST 컴포넌트를 만들지 않는다. 시험 Pet은 데이터 확정 뒤 Controller 소유 ST 컴포넌트를 생성하고 등록 전에 자동 시작 해제, AI schema 자산 지정, Brain 연결 후 Ready·Alive·Owner 검증과 함께 명시 시작한다. 설치 헤더에 맞춰 등록·재소유 순서를 시험한다.
- ST 선택 시 BB OwnerActor를 요구하지 않는다. FollowPawn은 Character 원본에서 읽는다. 중복 시작은 같은 Pawn·세대·자산이면 no-op. SetAndRunBehaviorTree는 ST Pet에서 거부. Ready인 Downed는 등록만 성공. Owner 상실·UnPossess·EndPlay에서 Brain/경로·구독 정리.
- 새로운 Idle 확장은 leaf 안에서만 처리한다. 유효 명령/경계 변화가 없으면 이동·공격 호출 0회. 미구현 종류는 Unsupported로 즉시 반환한다.
- StateTree 바인딩은 schema의 AIController → GetPawn으로 얻은 현재 Pet → 읽기 전용 정책 결과 순이다. 각 leaf의 Enter 조건은 다음 행동과 해당 수명 세대를 검사한다. 이동·시전 완료나 명령 적용은 Controller가 한 번으로 모아 공통 재선택 이벤트로 전달한다. 설치 API는 UStateTreeComponent::SendStateTreeEvent이며 이벤트 태그 하나를 알림용으로 제안한다. 전술별 태그를 상태 원본으로 복제하지 않는다. 각 leaf의 Exit는 소유한 핸들만 정리하고, 에디터에서 동일 leaf 재선택 시 불필요한 요청 재시작이 없는지 확인한다.
- World Automation은 격리 월드에서 러너를 직접 생성하고, FunctionalTest BP는 StartTest에서 호출하며, P08 ImGui는 시험 월드에서만 호출한다. 실행 ID로 중복 시작을 거부하고 완료/실패/timeout에서 자신이 만든 Pet·적·핸들을 정리한다. 월드 종료 시 통지 없이 취소한다. 운영 레벨에 자동 생성하지 않으며 Shipping에서는 실행 경로를 제외한다. BP 부모만 FunctionalTesting을 사용하므로 게임 모듈에 Developer 모듈을 공개 의존시키지 않는다.

**Editor and Asset Tasks**　UHT/UBT 후 에디터 재시작, StateTreeAIComponentSchema로 Root/Alive/Autonomous/Idle 생성, Context의 AIController→현재 Pet 검증. 시험 DA는 기존 검증된 Mesh·무기·스킬 참조를 복사한다. UI 메뉴명·MCP StateTree 편집 지원은 Unverified. 수동 편집 후 Compile/Save/재로드.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T03a | BT/ST 공존 | 한 월드에 기존 DA와 시험 DA | 준비 전/Owner 공급/재호출/UnPossess→재소유 | Pet별 실행 Brain 0→1, 재호출 중복 0, 구세대 이벤트 무효 | World Automation |
| T03b | Idle·Downed | 시험 Pet, 명령·적 없음 / 초기 HP 0 | 현재 위치 관찰→피해→명령→제거 | 살아 있으면 Idle·변위 허용오차 이내, Downed는 경로·공격·구독 0 | Functional |
| T03c | 선로딩 실패 | BT 누락 구형 DA, ST 누락 신형 DA | 동기/비동기로 각각 생성 | 선택 자산 누락 시 등록/Added 0, 예약·무기 lease 회수 | World Automation |

**Acceptance Criteria**　BT와 ST가 같은 Pawn에서 동시에 running인 관찰 0회. 기존 BT Owner 테스트 및 새 ST 시험 모두 통과.

**Build and Validation**　공통 빌드, schema/태스크 바인딩 컴파일·재로드, P01.Lifecycle와 T03a–c.

**Compatibility and Risks**　컨트롤러 재생성·자동 시작·BP 기본값이 실행을 앞당길 수 있음. 직렬화된 기존 DA를 일괄 저장하지 않는다.

**Rollback Boundary**　시험 DA/ST 참조 해제 후 신규 실행기 경로 회수. 기존 BT 경로 그대로 재실행 가능.

**Non-Goals**　이 단계에서 전체 Pet를 ST로 변환하거나 공격/이동 구현.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 시험 DA가 단독 실행·정지되는 증거가 P04 전제.

#### P04 — Anchor, 이동, Recall과 전술 복귀

**Status:** PLANNED

**Objective**　Follow·Guard·Free가 같은 위치 판정과 경로 수명 계약을 사용하게 한다.

**Requirements**　R02, R03, R07–R10, R12, F01·F03 경계

**Prerequisites**　P03 단일 실행, NavMesh가 있는 격리 구역, 복귀 정책 승인.

**Current Implementation**　Radar는 Owner 거리 한계와 산술 클램프를 쓴다. 설치 엔진 MoveTo는 즉시 결과와 요청 ID, OnMoveCompleted는 개별 요청 결과를 제공한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Data/PetBaseDataAsset.h, Character/Pet/PetCompanionCharacter.h/.cpp | AI 설정과 Guard 위치 (Proposed) | 활동·복귀·재요청·오프셋 조정값과 지점 검증 결과 적용 | 경계 동작을 데이터로 조정 |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp (P03 Proposed), Character/Pet/PetCompanionAIController.h/.cpp | Returning, OnMoveCompleted, 이동 기록 (Proposed) | 소유 세대와 요청 ID가 맞는 이동만 종료 | 실패와 뒤늦은 성공 구분 |
| Modify | /Game/AI/Pet/ST_PetCommand, /Game/Data/Pets/DA_Pet_AI_Pilot (P03 Proposed) | Returning, Idle, Anchor 설정 | 전이와 완료/재계획 조건 연결, 시험 값 저장 | 경계 왕복 확인 |
| Add | Proposed Tests/PetAINavigationTests.cpp | Anchor·경로 결과 (Proposed) | 투영 전후와 이동 상태를 각각 검사 | 경계 떨림 재현 |
| Modify | Tests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 복귀·경로 ID·경계 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |

**Implementation Details**

- Follow의 대기는 범위 안 현재 위치, 이동은 Player가 시작 반경을 넘을 때 슬롯 대형 지점으로 복귀. Free는 자동 복귀가 없고 Guard는 고정 좌표 기준으로 동일 알고리즘 적용. Guard 발령은 Nav 투영·접근 가능 확인 뒤 원자적 교체.
- MoveTo 즉시 Failed/AlreadyAtGoal/진행을 구분한다. 진행만 ID 보관. 이미 도착이면 현재 Anchor·반경 확인 후 완료. 완료 콜백은 요청 ID·소유 세대·목표 리비전·실제 위치 검증. Abort와 부분 경로를 성공으로 세지 않는다. 새 목적지로 바꿀 때 기존 ID를 먼저 해제한다.
- 경로 실패는 다른 유효 오프셋으로 제한 재시도. 기한 소진 시 명시 Recall은 Failed, 보류 의도는 사유와 함께 종료. 경계 밖 자율 복귀는 Idle 대기 중 전투 차단을 유지하고 Anchor/Nav 유의 변화나 재시도 간격에서 재평가. Guard 좌표 영구 무효는 §8 fallback. 도달 불가에서 매틱 재발행 금지.

**Editor and Asset Tasks**　시작·완료·활동 반경은 P00에서 읽은 기존 유효 거리로 시작해 시험 DA에 명시 저장. 4개 오프셋, 투영, 장애물, 경계 밖 다층 위치를 확인. 좌표 진실값은 Character, 게임 표식 연결은 P08.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T04a | 경계·대형 | 서로 다른 슬롯 4개, 이동 Player | 시작 반경 안팎과 완료 반경 사이 왕복, Anchor 이동 | 히스테리시스 유지, 도달 가능한 서로 다른 목표, 안정 시 추가 요청 0 | Functional |
| T04b | Free/Guard와 Stop | Player와 Guard점 분리 | Free→Stop, Guard→Stop에서 외부 이탈, Recall 후 도착 | Free는 제자리, Guard는 Guard로, Recall 후 기존 Guard 재평가 | Functional |
| T04c | 경로 실패·오래된 완료 | 단절 Nav·새 명령·부분 경로 | 이동 대체 후 옛 ID 완료, 투영 실패·부분 도착 전달 | 옛 완료 무시, 허위 성공 0, 기한 내 실패 사유 기록 | Automation/Functional |
| T04d | 설정 유효성 | 시험 AI 설정 복제 | 0·NaN 주기·역전 반경·과대 오프셋 입력 | 부적합 값 거부, 마지막 유효 상태 보존 | Automation |

**Acceptance Criteria**　도착 판정은 반경과 유효 경로를 모두 만족한다. 복귀 중 탐색·신규 공격 0, 무효 Guard로 기존 Anchor 손실 0.

**Build and Validation**　UHT/UBT, 에셋 Compile/Save/재로드, T04와 재소유 회귀. 정밀도 허용치는 시험 DA·Nav agent 기준으로 기록.

**Compatibility and Risks**　Nav 투영은 경로 보장이 없다. stale 콜백 차단을 새 이동을 중단시키는 전역 StopMovement로 대체하면 회귀한다.

**Rollback Boundary**　시험 트리의 Returning 전이와 이동 요청부, DA 설정만 격리하여 P03 Idle 시험으로 복귀.

**Non-Goals**　실제 승마, EQS, HUD 표식, 순간이동 구제.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 복귀 실패/경계 제한이 관측된 뒤 전투 진입 허용.

#### P05 — Pet 중심 탐지·표적 유지·일반 전투

**Status:** PLANNED

**Objective**　전술 경계 안의 실제 공격 지점으로 이동해 기존 전투 시스템을 호출한다.

**Requirements**　R02, R04, R07–R10, F02·F03 준비

**Prerequisites**　P04 이동·실패 사유 계약.

**Current Implementation**　IsValidAttackTarget은 Enemy 자격과 현재 사거리를 한 번에 검사한다. 사거리 밖의 적도 추적 후보일 수 있다. 기존 SetAttackTarget은 AI 조준과 공격 타이머 시작까지 수행한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (태스크는 P03 Proposed) | Chasing, Attacking, 후보 선택·공격점 (Proposed) | 자격·획득·경로·발사 판정 분리 | 가까운 신규 적 때문에 표적을 바꾸지 않음 |
| Modify | Component/PetCombatComponent.h/.cpp | SetAttackTarget, StartAttack, ExecuteAttack, OnAttack, BuildAttackInfo, GetCurrentTarget | 받은 세대를 유지하고 발사 권한·유효성을 모든 재시작/발사 경로에서 검사 | 풀 재활성·Stop 직후 오발 차단 |
| Keep | Data/CombatDamageEvent.h/.cpp, Component/EnemyDetectorComponent.h/.cpp | FCombatTargetRef, GetCachedEnemies | 대상 참조 계약과 기존 BT 소비 경로 유지 | 피해 및 구·신 실행기 호환 |
| Modify | /Game/AI/Pet/ST_PetCommand (P03 Proposed) | Chasing/Attacking | 사거리·도달·실패 전이 구성 | 새 행동만 Combat에 권한 부여 |
| Add | Proposed Tests/PetAITargetTests.cpp | 탐지·추적·발사 자격 (Proposed) | 적 생명 세대와 목적지 검증 | 표적 뒤바뀜 회귀 방지 |
| Modify | Tests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 적 후보·풀 세대·공격 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |

**Implementation Details**

- ObjectType Enemy 범위 조회는 제한 주기로 활성화하고 슬롯별 위상을 분산한다. 캐시 후보를 Actor별 중복 제거, 동일 월드·생존·피해 가능·허용 대상 확인. 자율 표적은 살아 있고 탐지/추적 범위와 전술 경계 내에 유효 지점이 있는 동안 유지한다. 유효성을 잃으면 발사 권한 해제→다른 후보를 한 번 평가한다. 동률 후보는 월드 내 안정 순서로 고른다.
- 사거리 밖 적에게는 SetAttackTarget을 호출하지 않는다. 무기/Stat 사거리와 후보 위치에서 §8 검증을 수행해 목적지로 이동한다. 공격 진입 시 세대가 고정된 표적을 Combat에 위임한다. 장비 변경·공격 속도 변경·시전 종료·타이머/외부 OnAttack도 현재 권한과 세대를 재검사한다. 사거리 이탈 시 Attacking 종료→재접근, Stop은 표적과 타이머 해제.
- 기존 AActor* 호출자는 SetAttackTarget 시점에 Capture하는 호환 진입점을 유지한다. 신규 AI는 이미 획득한 FCombatTargetRef를 전달한다. GetCurrentTarget의 Actor 조회와 기존 테스트를 보존하고, 발사체 호밍·무기 문맥에는 동일 검증 대상을 전달한다. Enemy 사망/Destroy/풀 전환을 재평가 신호 또는 주기 검사에서 잡고 각 발사 직전에도 확인한다.

**Editor and Asset Tasks**　ST의 Chasing/Attacking 태스크에 현재 Controller/Pet 읽기만 바인딩. 실제 Enemy 충돌 오브젝트형, 사거리 경계·시야 채널/피격 지점은 PetTest의 무기·장애물로 확인 후 고정. 신규 자율 탐지 대상으로 장치를 포함하지 않는다.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T05a | 표적 유지·탐지 범위 | 원래 적이 유효, 더 가까운 적 추가 | Follow와 Player에서 먼 Free/Guard로 탐색→원래 적 제거 | 기존 표적 유지 후 유효 후보 재선택, 먼 Pet도 자기 주변 탐지 | Functional |
| T05b | 사거리·경계·Stop | 서로 다른 사거리와 경계 밖 적 | 범위 출입·벽/경계 접근→Stop→스탯 변경 | 허용 공격점에서만 발사, Stop 후 신규 공격/스킬 0 | Functional |
| T05c | 풀 재사용과 범위 밖 추적 | A를 획득한 뒤 같은 Actor를 다른 세대로 재활성 | 오래된 이동/공격 타이머 실행, 새 세대로 재획득 | 이전 세대 발사 0, 새 명시 획득만 성공 | World Automation |
| T05d | 실패 후보 격리 | 도달 불가 적과 도달 가능 적 공존 | 후보 실패·유예 만료·유효 표적 유지 평가 | 실패 적 무한 재요청 0, 다른 적 정상 선택 | Automation |
| T05m | 장치와 일반 적 구분 | 피해 가능한 일반 Actor와 준비 Enemy를 같은 반경에 배치 | 자동 획득과 명시 대상 자격 함수를 호출, P07에 실제 Focus로 재실행 | 자동 후보는 Enemy만, 현재 장치 명시는 UnsupportedTarget, 상호작용 0 | Automation/Functional |

**Acceptance Criteria**　사거리 밖 후보는 추적 가능하며 실제 발사는 기존 Combat의 유효 범위에서만 발생. 세대 교체·Stop 직후 신규 타격 0.

**Build and Validation**　UHT/UBT, T05와 P02.ItemTransaction/P03.ProjectilePool/P07.WeaponAttackLease 회귀. 무기 발사·효과는 월드에서 확인.

**Compatibility and Risks**　기존 무기 교체가 StartAttack을 재호출할 수 있다. 기존 BT 및 독립 Combat 테스트의 명시적 대상 설정 권한을 유지한다.

**Rollback Boundary**　ST Pet의 전투 leaf만 비활성화하고 기존 BT·장비 경로 재검증. 세대 보호 변경은 별도 회귀 판정.

**Non-Goals**　새 피해 계산, 상태이상 재설계, 전역 Enemy 레지스트리.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 공격 중지와 재시작이 단일 권한으로 동작한 뒤 P06.

#### P06 — 시전 보호와 수동·자동 사용

**Status:** PLANNED

**Objective**　즉시/지연 시전 및 모든 종료 사유에서 최신 명령을 정확히 한 번 재평가한다.

**Requirements**　R03, R05–R07, R12

**Prerequisites**　P05, 시전 중 교체·Stop/수동 정책 확정.

**Current Implementation**　TryUseActiveSkill은 시전 스냅샷과 세대 보유. CompleteActiveSkillCast와 CancelActiveSkill에는 StartAttack 재개 경로가 있다. Effective skill 및 lease 로드 세대는 Combat 소유다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Component/PetCombatComponent.h/.cpp | TryUseActiveSkill, CompleteActiveSkillCast, CancelActiveSkill, ShutdownCombat | 종료 사유·시전 세대 통지(제안), 공통 정리 후 권한 기반 재개 | 동기 완료·취소·실패 분기 일치 |
| Modify | Character/Pet/PetCompanionCharacter.cpp, Character/Pet/PetCompanionAIController.h/.cpp | EnterDowned, 설정 적용, 시전 종료 수신 (Proposed) | 생존 게이트 후 대기 의도 재평가·콜백 해제 | Downed/제거 후 재시작 차단 |
| Modify | AI/Pet/PetStateTreeTasks.h/.cpp, /Game/AI/Pet/ST_PetCommand (P03 Proposed) | Casting | 진입 전 지시 예약, 시전 중 이동·일반 공격 소유권 회수 | 일반 명령이 진행 중 시전을 끊지 않게 함 |
| Keep | Data/PetActiveSkillDataAsset.h, Combat/PetActiveSkillAssetPreloader.cpp | 스킬 정의·lease | 기존 Self/Enemy·아이템 override·쿨다운 유지 | 데이터 호환 |
| Modify | Tests/PetActiveSkillTests.cpp | 시전 종료 시나리오 (Proposed) | 정의 검증에 실행 계약 테스트 추가 | 정상·비정상 종료 구분 |
| Modify | Tests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | 즉시/지연 시전 및 중단 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |

**Implementation Details**

- 자동 스킬은 Alive·자율전투 허용·AutoSkill·비복귀·유효 조건에서만 평가. 수동 UseSkill은 AutoSkill/Stop을 우회하지만 대상/로딩/쿨다운/시전 가능 조건은 동일. 요청 당시 유효 후보가 없고 Self형이라도 기존 Combat 자격 검사를 그대로 통과해야 한다.
- 리스너·요청 식별자를 TryUseActiveSkill 전에 연결한다. 0초 스킬은 호출 스택 안에서 끝날 수 있다. 종료를 기록한 뒤 이미 끝난 시전에 Casting leaf를 남기지 않는다. 타이머 해제·시전 기록 해제·종료 통지는 세대별 1회. ExitState가 보통 명령 때문에 Combat::CancelActiveSkill을 부르지 않게 한다.
- 완료·대상재검사 실패·효과 실패·강제 취소·로드 교체를 구분한다. 이미 시작된 시전은 캡처한 스킬/lease로 끝낸다. 대상 사망이면 효과 생략 후 풀기. Downed/제거는 의도 무효화부터 수행. ST 모드에서는 종료 후 §8 재평가를 통해서만 일반 공격 재개, 레거시에서는 기존 재개 경로 유지.

**Editor and Asset Tasks**　기존 DA_Skill_TestPowerShot, DA_Skill_TestHealingField 등은 재사용. 시험용 메모리 복제본으로 0초/지연, 쿨다운, 실패를 설정한다. ST의 Casting은 Combat 사실을 읽고 일반 전술 전이로 중단하지 않는다.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T06a | 자동 끔·수동 일회 | 두 Pet의 AutoSkill 설정 다름, 적/부상 아군/쿨다운 준비 | 전체 UseSkill→즉시 재입력, Stop 이후 명시 수동 | Pet별 결과, 적격 Pet만 1회 시전, 부적격 사유 식별 | Functional |
| T06b | 시전 보호·연속 명령 | 지연 시전 중 | Stop→Guard→Focus→Recall, 수동 한 건 추가→완료 | 원 시전 1회 종료, 최신 의도 적용, 복귀 중 새 발사 0 | Functional |
| T06c | 비정상 종료와 동기 완료 | 0초, 표적 소실, Downed, 제거, 효과 실패 각각 | 종료 중 재진입·옛 타이머도 호출 | 시전/잠금/타이머 잔류 0, 중복 통지·사후 발사 0 | World Automation |
| T06d | 스킬 교체 중 시전 | override A 시전, B 로드 지연 | 무기/스킬 교체 후 A 완료, 지연 로드 도착 | A는 캡처된 효과만 수행, 이후 요청은 현재 유효 B 검증 | World Automation |

**Acceptance Criteria**　종료 케이스별 수신/종료 결과와 시전 세대가 대응한다. 수동 거부가 쿨다운을 새로 시작하지 않고 Downed Pet은 공격을 재개하지 않는다.

**Build and Validation**　UHT/UBT, ST Compile, ActiveSkill.Definition/P04.Health/T06, 효과·투사체 실행은 월드 검증.

**Compatibility and Risks**　공격 잠금을 두 컴포넌트에서 따로 유지하면 해제 누락 가능. Combat 스냅샷에서 파생한다.

**Rollback Boundary**　새 종료 구독·Casting leaf·명령 연결을 함께 회수, 기존 스킬 데이터 보존.

**Non-Goals**　스킬 종류 추가, 이미 발사된 탄환 강제 소멸, 부활.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 보류 지시가 안전하게 실행되는 증거 후 Focus 확장.

#### P07 — Focus와 전술별 공격점 판정

**Status:** PLANNED

**Objective**　명시 표적을 끝까지 식별하고 Follow·Free·Guard의 후속 전술을 결정한다.

**Requirements**　R03–R05, R07–R12, F02·F03 준비

**Prerequisites**　P04–P06, Follow 경계 예외와 Guard 정책 확정.

**Current Implementation**　Combat의 SetFocus는 조준 회전이다. Radar의 후보 클램핑은 Guard 내부 실사격/도달 가능 판정으로 쓸 수 없다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp, AI/Pet/PetCommandPolicy.h/.cpp (정책은 P01 Proposed) | Focus/Recall 결과, Guard 후속 전술 (Proposed) | 대상 세대와 순번을 유지하고 전술 전환을 원자 처리 | Focus 종료 후 올바른 전술 복원 |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp, AI/Pet/PetStateTreeTasks.h/.cpp (태스크는 P03 Proposed) | 공격 가능 위치 평가 (Proposed) | 경계 내 공격점·경로·시야를 판정해 조건부 Follow 적용 | 적 중심점만으로 판단하는 오류 방지 |
| Modify | /Game/AI/Pet/ST_PetCommand (P03 Proposed), Tests/PetAITargetTests.cpp (P05 Proposed) | Chasing, Attacking, Returning | 같은 leaf에서 명시 대상 우선, 종료 시 기존 정책 재평가 | 별도 Focus 행동 트리 중복 방지 |
| Modify | Tests/PetAIWorldScenario.h/.cpp, /Game/Tests/PetAI/L_PetCommands (P03 Proposed) | Focus 내부/외부/불명 지형 | 단계별 시나리오와 필요한 격리 배치 추가 | 실제 월드에서 종료 조건 판정 |

**Implementation Details**

- Focus 수신은 전투 준비된 적·세대·동일 월드·피해 가능 여부를 확인한다. 현재 사거리 밖도 후보로 받는다. 기존 자동 대상의 발사 권한은 해제, Casting 중이면 완료 뒤 시작. 기존 Focus에 새 유효 Focus가 오면 이전 순번은 Superseded.
- Guard에서 현재 위치/허용 Nav와 사거리 교집합을 §8 방식으로 확인한다. Guard 내부 공격점이 있으면 Guard 경계 제한을 계속 적용한다. 내부 불가가 확정되어 Follow로 바뀐 경우 새 Focus가 이후 실패해도 Follow 유지. 불명 또는 시간 초과이면 기존 Guard를 유지한 채 실패.
- 성공적으로 유지된 Focus는 표적 죽음/소실·경로 실패·취소까지 지속. 공격 1회로 자동 해제하지 않는다. 재계획 시 표적 세대와 이동 권한 재검사. Focus 동안 새 자동 대상 획득 차단. 수동 스킬 1회 종료 뒤 기존 Focus 유효하면 재개.
- 사망 확정과 단순 소실을 구분한다. 현재 HandleDeath의 OnEnemyKilled는 보상 조건부이며 OnEnemyDeactivated는 선언만으로 방송을 보장하지 않는다. 해당 표적·세대의 확인된 치명타 결과가 있으면 Completed, 다른 경로에서 표적 자격만 사라졌으면 TargetLost로 기록한다. 두 결과 모두 명령을 끝내며 재생성된 Actor를 이어서 쫓지 않는다. 종료 원인을 확인할 수 없는 죽음을 처치 성공으로 추정하지 않는다.

**Editor and Asset Tasks**　PetTest에서 경계 밖이지만 안에서 사격 가능한 배치, 벽으로 시야 차단, 내부 경로 단절, 외부에서만 접근 가능한 배치, 움직이는 표적을 재현한다. 전술 전환과 Guard 표식 통지는 같은 명령 ID로 대조한다.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T07a | Follow/Free·Focus | 자동 표적 A, 지정 B가 Follow 경계 밖 | Focus B→더 가까운 C 등장→B 사망 | B 우선, Follow는 이후 복귀, Free는 제자리 재평가 | Functional |
| T07b | Guard 공격점 3값 | 내부 사격 가능/불가능 확정/탐색 불명 | 같은 경계 밖 적에 각각 Focus, 벽과 경로 변경 | 차례로 Guard 유지/Follow 영구 전환/Guard 유지+실패 | Functional |
| T07c | 사라진 표적·오래된 경로 | 시전 중 Focus 대기/이동 중 풀 재사용 | 대상 Destroy·재활성·단절, 옛 완료 뒤 새 명령 | 낡은 Focus·이동으로 공격 0, 실패 사유·전술 정확 | World Automation |
| T07d | 복귀·Stop·Focus·수동 경합 | Recall 중 Stop 켜짐, AutoSkill 켬 | Focus와 수동 발령→복귀 완료→수동/쿨다운→Focus 종료 | 복귀 중 보류, 명시 행동만 수행, Stop 계속 유지 | Functional |

**Acceptance Criteria**　같은 적 좌표에서 지형/사거리만 바꿔 서로 다른 Guard 판정이 재현된다. Focus 종료 후 예상 전술·Anchor·허용 정책 일치.

**Build and Validation**　공통 빌드·T07, P05/T06 회귀. 미확인 Nav 상황에서 자동 Follow 오전환 0.

**Compatibility and Risks**　후보 수 한계가 지오메트리 불가능 판정으로 잘못 변환될 위험. 검증 예산 소진은 불명으로 남긴다.

**Rollback Boundary**　Focus 분기와 Guard→Follow 전환만 회수, 기본 경계·일반전투 유지.

**Non-Goals**　장치 피해 실제 구현, EQS 활성화.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 전술 규칙과 사유가 확정되면 사용자 입력에 공개.

#### P08 — 게임 입력·표식·관찰 화면과 통합 조작

**Status:** PLANNED

**Objective**　키보드와 HUD로 실제 명령을 보내고, Pet별 수신 사유와 진행 상태를 볼 수 있게 한다.

**Requirements**　R01–R12 사용자 진입점과 월드 검증

**Prerequisites**　P02–P07, 입력·표식 표시 방식 확정. 기능이 검증된 시험 편성 사용.

**Current Implementation**　PlayerCharacter가 Enhanced Input을 바인딩하며 DefaultPlayerController는 GameOnly/UIOnly/GameAndUI를 전환한다. 기존 PetSelectionWidget은 상세 보기, GameDebugActor와 PetDebugComponent는 월드별 ImGui와 지연 액션을 관리한다.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Player/PlayerCharacter.h/.cpp, Core/DefaultPlayerController.h/.cpp | SetupPlayerInputComponent, SetUpPlayerInputMode, UI 모드 전환 | 선택·명령 입력, 현재 조준점의 적/지면 판독과 UI 포커스 검사 | 게임 플레이 입력 경로 제공 |
| Add | Proposed /Game/EnhacedInput/InputAction/ 아래의 IA_PetSelect1–4, IA_PetSelectAll, IA_PetFollow, IA_PetFree, IA_PetGuard, IA_PetStop, IA_PetAutoSkill, IA_PetFocus, IA_PetRecall, IA_PetUseSkill, IA_PetReset | Digital InputActions (Proposed) | 각 액션의 Started를 동일 명령 API에 연결 | 다른 키를 누른 채 입력해도 새 선택과 명령을 식별 |
| Modify | /Game/EnhacedInput/IMC_PlayerInputMappingContext, /Game/Bluepinrts/BP_PlayerCharacter | 매핑·InputAction 기본값 | 개별/전체 선택과 명령 키 연결 | 실제 게임에서 실행 |
| Modify | UI/PlayerHUDWidget.h/.cpp, /Game/UI/Main/WBP_PlayerHUDWidget | 전투 슬롯·명령 결과·Guard 표시 (Proposed) | 선택, 수신자별 사유, Guard 좌표의 화면 표시 | ImGui가 꺼진 게임에서도 피드백 |
| Modify | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, DrawSelectedPet, ApplyPendingAction | 조회·명령·회귀 시나리오 실행 및 결과 표시 | 기존 디버그 창 재사용 |
| Modify | /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands, Tests/PetAIWorldScenario.h/.cpp (P03 Proposed) | FunctionalTest, 공통 러너 | 장애물·Nav·다중 Pet 입력·통합 시나리오를 추가 | 원본 PetTest와 웨이브 보존 |

**Implementation Details**

- 키 1–4 단일 선택, 0 전체 선택(제안). 개별 Digital Action의 Started 한 번을 처리한다. 입력안은 숫자패드 1 Follow, 2 Free, 3 Guard, 4 Stop 전환, 5 AutoSkill 전환, 6 Focus, 7 Recall, 8 UseSkill, 9 Reset이다. 게임/PIE/ImGui 예약 키와 충돌하는 키는 P00에서 대체 키를 확정한 후 매핑한다. 전체 토글은 선택된 생존 Pet 중 하나라도 해당 설정(전투 허용 또는 AutoSkill)이 켜져 있으면 모두 끄기, 전부 꺼져 있으면 모두 켜기의 절대 설정으로 보낸다.
- Focus는 카메라 중앙 조준점의 유효 적, Guard는 지면 충돌점을 권한 측에서 Nav 재검증 후 제출한다. Trace 실패시 InvalidTarget/InvalidAnchor를 표시하고 과거 대상 재사용 금지. HUD에서도 버튼을 노출할 경우 동일 Manager dispatch 호출. 상점·보상·일시정지·텍스트 입력에서 게임 명령과 기존 좌클릭이 같이 실행되지 않게 입력 모드를 검사한다.
- Guard 표식은 Pet GUID별 투영된 월드 좌표를 HUD에 표시한다. 새 좌표 수락 때만 갱신, 화면 밖/카메라 뒤면 숨김, Reset·전술 해제·Downed·제거·월드 종료에서 해제. 같은 지점의 단체 Guard는 아이콘과 슬롯 번호를 묶는다. 위젯 재생성 시 Manager 스냅샷으로 복원, 중복 구독 해제.
- ImGui는 gameplay 선택과 검사 중인 Pet을 각각 표시한다. 생존·전술·행동·제어권·전투 허용·AutoSkill·현재/Focus 대상과 세대·Anchor/거리·탐지/사거리·Move ID/결과·시전 세대·현재/대기 지시·마지막 결과를 노출한다. Pet별 개수 상한을 둔 순번 이력에서 상태 전이·거절 사유·시나리오 PASS/FAIL/TIMEOUT 조회. UI 렌더 중 즉시 Destroy/변이시키지 않고 기존 지연 처리에서 요청한다.

**Editor and Asset Tasks**　원본 PetTest에서 UI와 ImGui를 확인한다. 독립 시험 맵에는 출발점·연속/단절 NavMesh·시야 벽·표적·4개 스폰 지점과 AFunctionalTest 기반 BP를 둔다. BP는 P03 공통 러너 시작/결과 통지→FinishTest만 담당한다. WBP 수정 전 실제 부모·트리·BindWidget과 입력 소비를 읽고 컴파일/저장/재로드한다. 구체적인 액션 키는 P00 충돌 조사 후 아래 조작안과 함께 확정.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T08a | 키 1–4/전체·혼합 결과 | 4마리 중 1 Downed, 1 스킬 불가 | 게임 키로 개별/전체 UseSkill, 빈 슬롯 선택 | 요청 수신자·Accepted/Deferred/Rejected가 HUD와 실행 결과에 일치 | PIE/Functional |
| T08b | Guard 표식 수명 | 2마리 같은 지점 Guard | 좌표 변경→위젯 재생성→Reset/제거, 지면 없는 곳 지정 | 표식 수·좌표·슬롯 일치, 실패는 기존 표식 유지, 잔류 0 | Functional/PIE |
| T08c | 입력 격리·표시 동등 | 상점/상세/보상 화면과 ImGui on/off | 같은 단축키·기존 이동/기본 공격/상호작용 시험 | UI에서 게임 명령 0, 게임에서 1회, HUD/ImGui/러너의 결과 ID 일치 | PIE |
| T08d | 독립 Functional 실행 | 격리 레벨 새로 열고 ImGui 끔 | 동일 시나리오 2회, 두 번째에 타임아웃도 유도 | 첫 실행 리소스 잔류 0, 실패가 개별 진단과 함께 종료 | Functional |

**Acceptance Criteria**　ImGui 없이 모든 명령을 게임에서 발령 가능하고 수신 Pet을 식별할 수 있다. 시나리오 러너를 Automation/Functional/ImGui에서 호출할 때 같은 사유를 관찰한다.

**Build and Validation**　UHT/UBT, BP·WBP·IMC·맵 재로드, 게임/에디터 포커스·시야·입력 4슬롯 실조작. 자동 입력만으로 UI 판정을 대체하지 않는다.

**Compatibility and Risks**　기존 Pet 상세 선택과 명령 선택이 결합되면 상점 수신자가 바뀔 수 있다. HUD가 시뮬레이션 상태를 수정하지 않게 한다.

**Rollback Boundary**　입력 매핑·HUD·표식과 시험 BP/맵을 회수. 명령 계약과 자동 테스트 유지.

**Non-Goals**　운영 맵 배치, 새 입력 프레임워크, 일반 UI 개편.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 모든 명령이 정상 게임 진입점과 시험 편성에서 통과하면 P09.

#### P09 — 운영 DA 전환·회귀·레거시 정리

**Status:** PLANNED

**Objective**　참조를 확인한 Pet부터 전환하고 최종 통합 증거로 기존 경로의 은퇴 여부를 결정한다.

**Requirements**　R01–R12 통합, F01–F03 경계 회귀

**Prerequisites**　P00–P08 통과. 해당 DA·BP·테스트별 참조 목록과 복구 기준점 확보.

**Current Implementation**　DA_Pet_Test_01·02와 BP_PetCompanionAIController 패키지에 BT_Pet 참조 이름이 있다. P01.Lifecycle은 BB OwnerActor와 누락 BT 실패를 직접 검사한다. 별도 BP 성능 시험 자산도 있다.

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

**Implementation Details**

- 1차는 기존 운영 DA 중 하나만 이행, 새 프로세스에서 시작 무기·스킬·장비·초기 Owner·UI·웨이브를 검증한다. 2차는 다른 DA, 다른 장비, 네 슬롯 혼합을 재검증한다. 실제 추가 DA와 파생 BP가 있으면 P00 목록에 이름별로 추가하고 승인 후 다음 묶음으로 진행한다.
- 일반 회귀는 Stat/Item·시너지·상태이상·풀 공유·투사체·기본/override 스킬·적 피해·보상·상점·상세·ImGui 및 Nav를 포함한다. 기존 콜백 경로와 데이터 로딩 실패 사례를 보존한다.
- 기존 BT/BB, Radar/Attack/Skill 서비스·태스크는 미이행 DA, 성능 테스트용 BP, 이전 저장 패키지의 참조를 별도 검사한다. 삭제 가능 집합과 보존 집합을 구체 파일별로 기록한다. 삭제는 기능 출시의 전제 조건이 아니다. 번들 전부가 레거시를 졸업한 경우에만 선로딩·컨트롤러·테스트의 구 분기와 필드를 같은 변경에서 제거한다.

**Editor and Asset Tasks**　Reference Viewer, BP 컴파일·저장·재로드, 테스트 맵과 시작 맵 로드, 선택 실행기 확인. `/Game/AI/Pet/BP_PetCompanionAIController` 기본값에 살아 있는 BT 참조가 있으면 역할과 파생 사용처부터 확인해 별도 계획에 포함한다. 핵심 에셋을 파일 시스템으로 이동·삭제하지 않는다.

**Tests**

| Test ID | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
| --- | --- | --- | --- | --- | --- |
| T09a | 실제 데이터 두 종류 전환 | 보호한 이전 DA와 운영 DT/시작 Player | 각 DA별 재시작·스폰·장비 교환·스킬·제거, P00 결과 비교 | 실행기 하나, 시작 장비·스킬·HP·알림·풀 사용권 정상 | World Automation/PIE |
| T09b | 네 Pet 최종 통합 | 다른 전술·스킬·속도, 적과 벽이 있는 월드 | Part III 통합 절차 실행, 교차 시전/제거 후 재소환 | 각 GUID별 기대 행동, 기존 수신자/세대 오염 0 | Functional |
| T09c | 성능·참조·복구 | 같은 월드·시드·웨이브·계측 설정 | 1/4마리 반복 측정, 이전 DA로 되돌려 재로드 | §10 지표 기준 충족, 구 참조 보존 또는 0 증명, 복귀 시 기존 BT 실행 | 성능/자산/PIE |

**Acceptance Criteria**　요구사항별 실제 테스트와 증거를 연결하며 에셋 저장·재로드, 단일 Brain, 사용자 조작과 세대 격리를 모두 입증한다. 기존 baseline 실패·성능 예산은 소유자가 합의한 기준으로 판정한다.

**Build and Validation**　공통 UBT 및 전체 BornToEndure.Pet, 신규 정책·월드·Functional 그룹, 대표 BP/맵 로드와 시각/입력 확인. 통과·실패·미실행을 별도 집계.

**Compatibility and Risks**　BP 직렬화와 태스크 에셋은 소스 참조 검색만으로 파악할 수 없다. 제거 가능한 파일과 동작 전환을 구분한다.

**Rollback Boundary**　DA별 원래 BT 참조·실행 선택으로 복귀. 삭제 단계는 소스·에셋·재저장된 참조자를 하나의 복구 단위로 보호한 뒤 실행.

**Non-Goals**　Enemy 전투 재설계, Mounted/장치/EQS의 실제 출하, 무조건적인 BT 에셋 삭제.

**Progress Record**　구현 NOT RUN · 변경 파일/에셋 없음 · 테스트 NOT RUN · 미결/결정 및 다음 단계 조건: 각 최종 요건 증거 확인 전 전체 완료로 표시하지 않는다.

## Part III. 통합과 추적성

### 요구사항 → 단계 → 테스트

| 요구 | 책임 단계 | 확인할 증거 | 필수 테스트 |
|---|---|---|---|
| R01 4슬롯·개별/전체 | P01, P02, P08 | 번호 고정, 그룹 일부 거절 사유와 실제 성공 수 일치 | T02a, T02b, T02c, T08a |
| R02 Idle | P03, P04 | 행동 없음에서 위치 유지, 다른 leaf가 종료됐을 때 1회 진입 | T03a, T03b, T04b |
| R03 Returning | P04, P06, P07 | 경계 복귀와 명시 복귀, 시전 보호, 도착 재평가 | T04a, T04c, T06b, T07d |
| R04 일반 전투 | P04, P05 | 탐지·표적 유지, 실제 사거리·경로, 사망/재사용 처리 | T05a, T05b, T05c, T05d |
| R05 능동 스킬 | P01, P06, P08 | 자동·수동 독립, 적격 여부, 즉시·지연 시전과 실패·취소 | T01a, T06a, T06b, T06c, T06d, T08a |
| R06 Downed | P02, P03, P06 | HP 0에서 강제 정리, 부활 없음, 명령 거부와 그룹 격리 | T02b, T03b, T06c, T09b |
| R07 Stop | P01, P04–P07 | 세 전술의 경계는 유지하고 자율 공격·스킬 정지, 명시 예외 | T01a, T04b, T05b, T06b, T07d |
| R08 Free | P04, P05, P07 | 플레이어를 멀리 이동시켜도 Pet 주변 탐지, 대상 없을 때 Idle | T04b, T05a, T07a |
| R09 Follow | P03–P05, P07 | 기본 전술, 대형 귀환, 히스테리시스, Focus 예외 종료 | T04a, T04c, T05b, T07a |
| R10 Guard | P04, P05, P07, P08 | 지정점 검증·표식·범위·자율 복귀/Stop 조합 | T04b, T04c, T05a, T07b, T08b |
| R11 Focus | P05–P07 | 보류·교체, 실제 공격점에 따른 Guard 유지/전환, 세대 상실 | T07a, T07b, T07c, T07d |
| R12 Reset/Recall | P01, P04, P06–P08 | Reset 전후 순번·설정, 일시 Player 복귀 뒤 Guard 복원 | T01b, T04b, T06b, T07d, T08b |
| F01 Mounted 경계 | P01, P03, P04 | 모의 Player 이동 권한에서 AI 이동 발행 0, 재소유 후 이전 ID 폐기 | T01m, T03a, T04c |
| F02 장치 경계 | P05, P07 | 피해 가능한 일반 Actor는 자동 표적 제외, 현재 미지원 명시 대상 거부 | T05m, T07c |
| F03 EQS 경계 | P04, P05, P07, P09 | 후보 공급 방식에 무관한 경계·도달 검증, 늦은 결과 폐기, 기준 비용 | T04c, T05d, T07b, T09c |

**의존 순서**는 P00 기준선 → P01 정책 → P02 슬롯 → P03 시험 실행기 → P04 복귀·이동 → P05 표적·공격 → P06 시전 → P07 Focus → P08 게임 조작 → P09 데이터 전환이다. 정책은 에셋보다 먼저 빌드한다. 시험 DA는 네이티브 선언과 시험 ST 컴파일 후 연결한다. 각 기능은 시험 ST에서 검증하고, 플레이어 입력과 표시가 완성된 뒤 기존 DA를 바꾼다.

### 최종 통합 절차

| 시험 | 초기 조건과 조작 | 합격 기준 |
|---|---|---|
| I01 네 마리 혼합 명령 | 서로 다른 GUID로 Follow·Free·Guard·Downed 편성. 전체 선택→UseSkill→개별 Focus→전체 Recall. 진행 중 한 마리 제거·같은 슬롯 재등록 | 슬롯별 수신 결과, 실행 횟수, 종료 사유 일치. Downed/신규 GUID에 과거 지시 0. 생존 Pet의 행동 지속 |
| I02 시전·경계·표적 교차 | Guard Pet이 지연 시전 중 Focus A→Stop→Focus B. B는 경계 밖에서 안쪽 사격점 존재. 다음 시도엔 안쪽 경로 제거. 적 사망 또는 동일 Actor 재활성 | 시전은 한 번만 끝나고 B만 평가. 첫 시도는 Guard, 두 번째는 불가 확정 뒤 Follow. 늦은 타이머와 이동 ID로 신규 세대 피해 0 |
| I03 복귀·Reset·표시 | 네 Pet을 분산, Guard 지점을 지정하고 Stop·AutoSkill 끔. 전체 Recall 도착, 이후 처리 중 Reset, UI 닫기/열기 | Recall 뒤 기존 전술·표식 복원, Reset 뒤 Follow·전투 허용·AutoSkill 끔·낡은 보류 없음. HUD와 ImGui 스냅샷 일치 |
| I04 게임 수명과 회귀 | 시작 스폰→상점/보상 장비 교체→스킬·시너지·상태이상→피해/Downed→제거→레벨 종료. 같은 조건 반복 | 기존 금액·장비·HP·풀/lease·소유 통지 계약 유지. 종료 후 명령·효과의 새 시작, 미해제 요청·월드 구독 0 |
| I05 성능·실행기 | 같은 웨이브/장애물/설정으로 기존 BT와 전환 Pet을 별도 실행. 스폰 수, 프레임 구간, 장비를 기록 | 실행기 중복 0. 탐색·재경로·대상 전환 수와 프레임 지표를 P00 합의 예산과 비교. 성능 주장에는 측정 로그 첨부 |

### 레거시 제거 목록과 최종 합격선

| 대상 | 선행 조치 | 제거 또는 유지 기준 |
|---|---|---|
| BT_Pet, BB_Pet, Controller의 StartedTree/BehaviorTreeAsset/SetAndRunBehaviorTree와 DA.BehaviorTree | 스폰 preload·동기 Init·BP CDO·파생 DA·기존 테스트별 전환 | 남은 BT fixture/성능 맵/지원 대상 이전 데이터가 쓰면 보존. 전환 후에도 이름 변경이나 물리 삭제는 별도 승인 |
| BTService_PetRadar, BTService_PetActiveSkill, BTTask_PetAttack | 새 ST에 단일 탐색·시전·공격 권한 이관 | 레거시 자산의 최종 참조가 없어야 클래스 제거 가능 |
| BTTask_MoveToAttackPosition, BTService_DetectEnemy | 실제 참조자를 에디터에서 식별. DetectEnemy 소스는 ABaseEnemy 기준, 새 경로는 ABaseEnemyCharacter 기준 | 이름 유사성을 사용 근거로 삼지 않는다. 무참조 증거와 시험 에셋 로드 성공 때만 제거 |
| Player의 EnemyDetectorComponent, Pet의 DetectionSphere, 기존 상세/보상 선택 | 다른 게임·BP 소비처 확인 | 신규 경로가 사용하지 않아도 독립 사용처가 있으면 유지. 장비·Stat·적 AI·데이터 행은 이행 대상 밖 |

최종 합격은 R01–R12의 표에 연결된 시험 통과, I01–I05 증거, 사용 중인 BP·ST의 컴파일/저장·재로드, 실제 키 입력과 시각 확인을 모두 요구한다. Shipping 외 테스트 코드와 에셋은 패키징 포함 여부를 확인한다. F01–F03의 합격은 현재 동작과 확장 경계의 검증까지다. 탑승 조작·장치 피해·실제 EQS 평가를 추가하려면 별도 요구사항과 검증 단계가 필요하다.

[쉽게 말하면] 첫 단계는 PetTest에서 지금의 두 Pet이 어떻게 움직이고 공격하는지 기록하는 일이다. 이후 시험 Pet에서 명령과 이동을 하나씩 검증한다. 네 마리에게 같은 명령을 줬을 때 누가 왜 움직였거나 거절했는지 확인할 수 있게 되면 기존 Pet 데이터를 차례로 전환한다. 현재 결과물은 계획서이며 구현·게임 테스트는 시작 전이다.
