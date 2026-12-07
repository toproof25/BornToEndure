# BornToEndure Pet System Rework Plan

## 0. 문서 정보

- **목적** — 현행 Pet의 소유권과 실행 경로를 근거로 개편 범위를 정의하고, 지정된 Phase ID만 구현·검증할 수 있게 한다.
- **기준** — 2026-11-28 KST, `D:\UnrealEngineProject\BornToEndure`, `main` `c50e92c`. 조사 시작 때 `Content/Bluepinrts/BP_PetCompanionCharacter2.uasset`에 기존 작업본 변경이 있었다. 라이브 조회 값은 당시 에디터의 작업본 기준이다.
- **엔진** — `BornToEndure.uproject`의 `EngineAssociation`은 `5.8`. 설치된 `D:/EpicGames/UE_5.8/Engine/Build/Build.version`과 에디터 시작 로그는 **UE 5.8.4 / CL 58902052**를 확인한다. `SpawnActorDeferred`, `FinishSpawning`, `APawn::PostInitializeComponents`, `AActor::TakeDamage`, `FDamageEvent`, `UGameplayStatics::ApplyDamage`는 해당 설치 엔진 헤더·구현 기준이다.
- **지침** — 프로젝트 루트 `AGENTS.md`와 `.editorconfig` 적용. 계획 경로와 조사한 게임 모듈·애셋·설정 경로에서 추가 `AGENTS.md`는 검색되지 않았다. 단계 승인 시점에 하위 규칙을 다시 확인한다.
- **표기** — **[VERIFIED]** 소스·에디터 조회·파일 목록에서 직접 확인. **[INFERRED]** 확인한 조건에서 도출한 결과로 PIE 재현 전. **[PROPOSED]** 향후 설계·시험 계약. **[UNVERIFIED]** 조회하지 못했거나 확인 수단이 제한된 사실. 이 문서의 단계 명세 전체는 **[PROPOSED]**이며 기존 심볼은 2절의 근거를 따른다.
- **상태** — `NOT_STARTED`는 구현·검증 착수 전, `IN_PROGRESS`는 승인 후 진행 또는 미통과, `BLOCKED`는 해결 조건이 명시된 차단, `COMPLETED`는 변경과 필수 검증이 모두 끝난 상태. 단계 상태는 6절을 기준으로 한다. 문서 작성 시 읽기 전용 조사는 P00의 입력이다.

## 1. 요구사항 및 확정 게임 디자인

| 영역 | 확정 요구사항 |
|---|---|
| Pet 정의와 책임 | 모든 Pet은 `ACharacter`. 종류·표시·설정은 `DT_Pet`과 Pet DA, 스탯·아이템·공격은 기존 PetStat·PetItem·PetCombat 컴포넌트. |
| 무기와 속성 | 무기 소유와 장착은 최대 한 개. 무기마다 공격 속성 하나. 초기 지원은 Normal, Fire, Water, Ice, Poison, Bleed. 대상 저항 적용. |
| 상태이상 | Fire→Burning, Water→Wet, Ice→Frostbite, Poison→Poisoned, Bleed→Bleeding의 연결을 지원. 속성과 상태이상은 각각 정의하며 실제 수치·기간·중첩은 데이터로 설정. |
| 무기 특수 효과 | 발동 확률, 적중 상태이상, 범위 속성 피해, 공격 시 일시 버프, 처치 효과를 선택적으로 구성. 미설정 무기도 유효하며 효과 연쇄의 무한 재귀를 차단. |
| 스탯 아이템 | 여러 인스턴스 소유. 공격력·공격 속도·이동·체력·방어력과 기타 스탯의 증감 및 한 아이템의 복수 시너지 태그를 지원. |
| 시너지 | 단계별로 스탯, 무기, 공격 특성, 스킬 강화·교체, Pet 고유 특성을 변경. 활성·해제·충돌을 결정적으로 처리. Fire 5/10의 Fireball→Dragon Flame→Fire Incarnate와 힐 Pet의 Poison 5 광역 힐→광역 독 공격을 표현할 수 있어야 한다. |
| 고유 액티브 | AI가 전술, 적·아군, 거리, 쿨타임, 시전, 생명 상태로 기회를 고른다. 실행·쿨타임은 CombatComponent가 최종 검증. 시너지에 따른 교체 후에도 슬롯 쿨타임 보존. |
| 전술 명령 | 개별·전체에 Follow, Guard, Focus, Recall, Cancel. Follow는 추적·교전·이탈 시 복귀. Guard는 플레이어가 멀어져도 지정 구역 유지. Focus는 일반 공격 가능 Actor를 포함해 지정 대상 우선. Recall은 공격·시전·이동을 끊고 먼저 복귀하는 일회성 명령이며 도착 후 Follow. Cancel은 Follow. 전술 명령과 현재 행동 상태는 독립. |
| 피격·Downed | 적·환경 피해 수용. 플레이어와 아군 Pet 공격은 Pet에게 피해 없음. 0 HP에서 Actor·목록·아이템·무기·시너지 유지. 이동·공격·시전·일반 명령 중단. 자동 부활 없음. 향후 명시적 부활을 수용하는 상태 계약만 둔다. |
| 외형·연동 | Pet별 Mesh, Idle, Walk/Run, Basic Attack, Skill Cast, Hit React, Downed 구성. 기존 Lobby, 선택, HUD, 상세/스탯/아이템, 상점, 레벨업, 디버그 및 통계를 회귀 검증. |

## 2. 기존 Pet 시스템 분석

아래에서 `S/`는 `Source/BornToEndure/`를 뜻한다. `/Game/...`는 Unreal 패키지 경로다. 코드와 에디터 관측의 기준은 0절에 기록했다.

### 프로젝트 설정과 도구

- **[VERIFIED]** 런타임 모듈 `BornToEndure`. `Source`에 Game/Editor 타깃이 있고, 관련 코드는 `Character/{Pet,Player,Enemy}`, `Component`, `AI/Pet`, `Item/{Weapon,Projectile}`, `Data`, `Core`, `Subsystem`, `UI`에 있다. `BornToEndure.Build.cs`에 `EnhancedInput`, `Niagara`, `NavigationSystem`, `AIModule`, `GameplayTags`, `ImGui`가 있고 `.uproject`에는 `Engine`, `AIModule`, `UMG` AdditionalDependencies가 있다. GameplayAbilities는 프로젝트에서 활성화되어 있으며 Pet 런타임에 GAS 도입은 계획하지 않는다.
- **[VERIFIED]** `DefaultEngine.ini`의 게임 기본 맵은 `/Game/Maps/MainLobby`, Editor 시작 맵은 `/Game/Maps/PetTest`. Gameplay GameMode와 GameInstance는 `/Game/Core`의 BP 경로를 사용한다. `Projectile`·`Enemy`·`Player` 오브젝트 채널은 각각 2·3·4. 실제 프리셋과 양방향 충돌은 관련 CDO와 P00/P03 테스트 기준으로 확인한다. `DefaultGame.ini`는 `PetData`, `PetItem`, `PetSynergy` 스캔 경로를 등록한다. `DefaultGameplayTags.ini`에는 Fire/Ice/Water/Lightning/Wind와 기존 시너지/아이템 태그가 있고 초기 신규 Poison/Bleed 속성은 등록되어 있지 않다.
- **[VERIFIED]** 프로젝트 범위 `ue-mcp` gateway는 micro, live, Editor 연결 성공. 프로젝트 경로 일치, Bridge API 3, plugin/client 프로토콜 2, 설치 플러그인 표기 1.4.15. 13개 저장된 handler 스키마 차이가 보고되어 호출별 스키마를 확인했다. `editor(get_world_state)`에서 당시 `/Game/Maps/MainLobby`, PIE/SIE 비활성, dirty package 0 확인. `PythonScriptPlugin`, `ModelingToolsEditorMode`, `GameplayAbilities`, `CascadeToNiagaraConverter`, `UE_MCP_Bridge`가 `.uproject`에서 활성. 프로젝트 설정으로 `animation`, `pie`, `epic` 등 전용 category가 비활성이다.
- **[VERIFIED]** `asset(read_datatable)`는 `assetPath`와 선택적 `columns`로 행을 읽었다. `bulk_read_properties`는 `assetPaths`와 `propertyNames`로 DA/BP CDO를, `read_properties`의 `expandDepth`는 BT의 소유 하위 객체를 읽었다. `read_graph`의 `includePins`, `maxNodes`로 BT 연결, `get_dependencies`/ `get_referencers`로 저장된 참조, `blueprint(read_component_properties)`의 `assetPath, componentName`으로 컴포넌트 설정을 확인했다. UMG는 `widget(read_tree)`, `widget(get_bind_widget_contract)`의 `assetPath` 형식을 검증했다. 기능 편집·저장·컴파일 도구의 가용성은 각 단계에서 별도로 확인한다.
- **[UNVERIFIED]** 범용 gateway에는 MCP prompt/resource 호출이 노출되지 않아 별도 UE-MCP workflow/Blueprint guide 전문은 조회하지 못했다. gateway `guide`와 프로젝트의 읽기 전용 규칙을 적용했다. 엔진 Native Toolset, 실제 BT 편집·PIE 자동화, AnimBP/Montage authoring 지원은 이 연결에서 확인하지 못했다. 필요한 경우 에디터에서 수동으로 읽고 승인 범위에서 편집한다.

### 생성·수명·식별자

- **[VERIFIED]** `Core/BornToEndureGameInstance`가 `UItemPoolSubsystem`에 테이블을 초기화한다. Lobby에서 `ULobbyPetSelectionWidget`이 실제 Pet RowName을 선택하고 `ALobbyPlayerController::TravelToGameplayLevel`이 대상 맵을 큐잉한다. `APlayerCharacter::BeginPlay`와 `PossessedBy`가 `TrySpawnStarterPet`을 호출하며 Authority·BegunPlay·Local Controller 조건을 확인한다. `TakePendingStarterPet`으로 해당 맵의 선택을 1회 소비한다.
- **[VERIFIED]** `Component/PetManagerComponent.cpp::SpawnAndAddPet`은 DA 동기 로드 → `SpawnActor`(Owner는 플레이어, 본 호출에서 Instigator 미지정) → `InitializeFromDataAsset` → `PetList.Add` → `SetFollowOwner` → `OnPetAdded(this)`. `APetCompanionCharacter`는 `ACharacter`, 기본 Stat/Item/Combat 및 DetectionSphere를 생성한다. BeginPlay에서 Stat 변경을 Combat(공속)과 Movement(이속)에 연결하고 Interface Provider를 주입한다. `InitializeFromDataAsset`는 Mesh를 `LoadSynchronous`로 적용하고 기본 스탯, 시작 무기, 이동 속도를 설정한다. 시작 무기 경로의 실패는 스폰 성공 결과로 전달되지 않는다.
- **[VERIFIED]** UE 5.8.4의 `UWorld::SpawnActor`→`PostSpawnInitialize`→`FinishSpawning`/ `PostActorConstruction`→`APawn::PostInitializeComponents`에서 Autopossess가 가능하다. `APetCompanionAIController::OnPossess`는 DA의 BT가 있으면 즉시 실행한다. `SetPlayerTarget`은 Controller의 BT가 있으면 `UseBlackboard`와 `OwnerActor` 세팅 후 `RunBehaviorTree`를 다시 호출한다.
- **[VERIFIED]** `/Game/Bluepinrts/BP_PetCompanionCharacter`와 `/Game/Bluepinrts/BP_PetCompanionCharacter2` 모두 `PlacedInWorldOrSpawned` 및 `/Game/AI/Pet/BP_PetCompanionAIController`를 사용. 두 BP의 `PetBaseData`는 각각 null, `DA_Pet_Test_01`. 양쪽 BP와 AI BP는 각각 해당 C++ 클래스의 직계 자식이다. `BP_PlayerCharacter.PetManagerComp.DefaultPetClass`는 `BP_PetCompanionCharacter2`, `SpawnOffsetDistance`는 120 cm. `BP_LobbyPlayerController.GameplayLevel`은 `/Game/Maps/PetTest`. GameInstance BP의 세 DT 참조도 실제 값을 확인했다. AI BP의 BT 기본값은 `BT_Pet`. **[INFERRED]** 런타임 스폰에서 CDO DA가 있는 Pet은 요청 DA/Owner/스탯 전에 BT 시작 호출에 들어갈 수 있다. CDO DA가 비어 있고 Controller BP에 기본 BT가 있으면 Owner 설정 시 뒤늦게 실행 가능하다. 둘 다 없으면 `SetFollowOwner`만으로 실행되지 않는다. 첫 Service tick의 실제 시점과 `RunBehaviorTree` 재호출의 효과는 P00에서 확인한다.
- **[VERIFIED]** `RemovePet`은 목록 제거 결과 확인 없이 방송·Destroy한다. Manager는 Pet 목록을 보유한다. Combat은 EndPlay에서 공격 타이머와 FX preload를 해제하며, 현재 무기 Actor를 Destroy하는 경로는 이 메서드에 없다. Item 쪽 DA 비동기 콜백은 `CreateUObject` 약한 바인딩을 사용하고 Manager 목록의 외부 파괴를 정리하는 경로는 확인되지 않았다. `PetRowName`은 종 ID. 실제 선택·제거는 Actor 포인터, 아이템은 GUID. `GetIcon`은 실패한 행 조회를 체크하지 않는다.
- **[INFERRED]** 같은 RowName 두 Pet은 관리·선택에서 구별되고 PlayerState의 RowName 기반 전투 통계에서는 합산된다. 제어·효과 식별에 종 ID를 사용하면 동일 종이 충돌한다.

### 스탯·아이템·시너지

- **[VERIFIED]** `PetStatTypes.h`: AttackPower, MaxHealth, CurrentHealth, Defense, Crit Rate/Damage, Attack/Move Speed, Detection/AttackRange, Luck, Fire/Ice/Wind/Poison/Bleed 보너스. `UPetStatComponent`가 기본값·캐시를, `UPetItemComponent`가 런타임 modifier 배열을 소유. 일반 계산은 `(Base + ΣAdd) × Π(1 + Mod)`, 첫 Override에서 즉시 반환. `RecalculateStat`은 해당 키 제거 후 계산·`OnStatChanged(Type, NewValue)` 방송. `GetFinalStats`는 캐시 자체를 넘긴다. CurrentHealth는 enum 및 DA 데이터이며 Pet에는 HP 소비·Downed 경로가 없다. 방어·속성 보너스도 현재 Pet 피격에 적용되지 않는다.
- **[VERIFIED]** `DT_Pet`의 실제 RowName과 RowID는 `Pet_01`, `Pet_02`. 각각 `/Game/Data/Pets/DA_Pet_Test_01`, `DA_Pet_Test_02`가 참조된다. 둘 다 `BT_Pet`, 시작 무기 `Weapon_Fire_01`, Max/CurrentHealth 100, Defense 1200, AttackSpeed 3, MoveSpeed 500, DetectionRange 1500, AttackRange 500, CritRate 50, CritDamage 1.5. 공격력은 50과 30, 속성 보너스 Fire/Ice/Wind/Poison/Bleed는 10/20/30/40/50으로 저장되어 있다. 두 DA Mesh는 각각 Polyart `Mushroom_SK`, `TurtleShell_SK`.
- **[VERIFIED]** `FItemDataHandle`은 타입과 RowName으로 실제 조회한다. 무기 추첨은 행의 `ItemID`를 핸들에 넣으므로 `ItemID == RowName` 계약이 필요하다. `DT_WeaponItem`은 `Weapon_{Fire,Lightning,Wind,Water,Ice}_01` 5행, 모두 이 계약을 만족. 가격·표시·DA 참조는 Weapon DT, 무기 클래스/발사체·프로젝트 FX/태그는 무기 DA. Stat DT 16행은 `StatModifiers`, `SynergyTags`를 행에 직접 둔다. StatItem DA 포인터 컬럼은 없다. `/Game/Data/Items/StatItems/DA_Item_AttackUp_Basic` 파일은 존재하며 현재 DT 지급의 권위 데이터는 Stat 행이다.
- **[VERIFIED]** `UPetItemComponent::AddItem`은 `FGuid::NewGuid`로 인스턴스 생성, Stat의 각 modifier에 같은 GUID 복사, 무기는 `WeaponItemDataHandle` 설정 뒤 Combat 초기화. 모든 인스턴스를 `OwnedItems`에 추가한다. 이 경로는 `LoadedData`를 채우지 않으며 유효하지 않은 행/Owner 역참조 경로가 있다. Remove는 행 타입으로 분기하지 않고 `LoadedData` 또는 modifier 제거를 호출한다. `OnItemRemoved`와 `OnSynergyChanged`는 방송하고 `OnItemAdded` 방송은 주석 상태다. Manager는 결과가 없는 지급/제거 API를 호출한 뒤 `OnPetItemReceived(TargetPet)`를 방송한다.
- **[VERIFIED]** `CheckAndUpdateSynergies`와 `GetDominantElementTag`는 `LoadedData->SynergyTags`만 집계한다. `LoadSynergyDataAsync`는 PrimaryAsset 목록을 불러오며 완료 후 즉시 재평가하지 않는다. 기존 조건은 모든 명시 태그의 수량 충족. 활성화 시 보너스마다 새 GUID를 만들고 이를 저장하지 않는다. 해제 경로는 활성 DA 제거와 이벤트만 수행한다. `DA_Synergy_Test_Fire` 실제 조건은 `Item.Synergy.FireSet ×1`, 보너스는 기본 가산 Defense +999. `Stat_Fire_01`에는 해당 태그와 `Item.Element.Fire`가 있다. `Stat_Crit_01`에는 +0.08 확률과 +0.2 배율이 있다. 5/10 단계는 신규 디자인이다.

### 공격·피격·보상

- **[VERIFIED]** `UPetCombatComponent`가 약한 공격 대상과 Focus, 반복 타이머를 소유. `SetAttackTarget`에서 시작, 대상 제거/Abort에서 `ClearAttackTarget`, 공속 변경 시 `RefreshAttackTimer`, 주기 `1 / AttackSpeed`(≤0은 1초). `BuildAttackInfo`는 FP 크리티컬 비교와 AttackPower×CritMultiplier만 실제 payload에 넣고, 읽은 속성 보너스는 쓰지 않으며 `ElementTag` 설정 코드는 주석이다. `ExecuteAttack`은 약한 대상 유효성 중심이며 사거리·적 생존·팀은 자체 검증하지 않는다. `OnAttack(FVector)`라는 별도 직접 공격 진입점도 있다.
- **[VERIFIED]** `InitializeDefaultWeapon`은 공격 중단 후 구 Actor Destroy → DA 로드 → 무기 Spawn → 초기화·Owner/Instigator(Pet) 설정·부착 → 타이머 시작. `AFireWeapon`은 `UObjectPoolSubsystem`에 발사체 클래스 등록 후 요청한다. 풀은 클래스별 참조 수와 Actor 목록을 공유하고 마지막 `RemovePoolActor`에서 그 클래스의 Actor를 Destroy한다. `FireProjectile`이 `FPetAttackInfo`, 피해량, 속도를 기록한다. `DeactivateActor`는 시각·충돌·이동을 끄지만 payload·Owner·Instigator·homing 상태를 전부 초기화하지 않는다.
- **[VERIFIED]** 무기 DA 5개는 `/Game/Data/Items/WeaponItems/FireWeaopnItems/`의 `DA_Weapon_{Fire,Lightning,Wind,Water,Ice}_01`, 클래스 `BP_RifleWeapon1`, 발사 1발/1200 cm/s/크기 1. Fire는 `BP_BulletProjectile`, 나머지는 `BP_ArrowProjectile`. 무기 BP의 부모는 `AFireWeapon`, 두 발사체 BP의 부모는 `ABulletProjectile`. Fire의 DA 시너지 태그는 FireSet, 나머지 4개는 IceSet. 두 발사체 CDO 수명 3초, Bullet의 DamageType 미설정, Arrow는 Engine DamageType. UE `ApplyDamage`는 미설정 DamageType을 기본 클래스로 대체한다. Bullet과 Arrow의 `SphereComp` CDO는 5 cm의 Custom/Projectile 오브젝트와 Enemy 응답을 명시하며, Arrow는 Pawn Ignore도 지정한다. `BP_PetCompanionCharacter2` 캡슐은 Pawn, `BP_TestBaseEnemyCharacter.AttackRangeCollision`의 CDO는 Enemy 오브젝트, QueryOnly 및 Pawn Overlap이다. 런타임에서 최종 충돌 응답이 적용되는지는 미시험이다.
- **[VERIFIED]** `ABulletProjectile::OnProjectileHit`는 적에 HitInfo 전달 후 일반 Actor에도 `ApplyDamage`를 호출하고 부모에서 풀 반환한다. `ABaseEnemyCharacter::TakeDamage`는 Causer/Controller와 발사체가 유효한 경우에만 HP를 차감한다. `UElementCombatComponent`는 `FEnemyDataRow::ElementResistances`를 맵에 넣고 태그 매치 시 `Damage × (1 - R)`를 적용. 재초기화에서 맵을 먼저 비우지 않는다. `DT_EnemyData`의 `Test_1`은 Fire 0.1, Water 0.9, Wind 0.5, `Test_2`와 `Test_3`은 저항 배열이 비어 있다. 적은 차감 후 Instigator Pawn이 Pet일 때만 기여와 사망 처리를 이어간다. 풀에 반환된 Actor는 유효 포인터로 남을 수 있다. `AEnemySpawner::SpawnEnemy`는 `RequestPoolActor`로 먼저 활성화, 후속 보상 등록·`InitializeEnemy`·좌표 적용을 한다. 초기화 전 활성 피해를 막을 P03 게이트가 필요하다. `ABaseEnemy`는 별도 레거시 경로이며 신규 wave 경로의 타입은 `ABaseEnemyCharacter`.
- **[VERIFIED]** `ABaseEnemyCharacter::HandleDeath` → `OnEnemyKilled(FEnemyRewardPayload)` → `UPlayerExperienceComponent::OnEnemyKilledHandler`에서 EXP·Gold·레벨업 및 `ACombatPlayerState::UpdateDamageStats`로 집계. 현행 Pet 기여 키는 RowName. 적 근접 Overlap은 `APlayerCharacter`만 대상으로 삼고 `AttackPlayer`는 10 피해를 적용. Player는 `UPlayerHealthComponent`로 위임한다. Pet은 별도 `TakeDamage` override가 없다.

### AI·애셋·애니메이션

- **[VERIFIED]** `/Game/AI/Pet/BT_Pet`의 루트 Selector 서비스는 `BTService_PetRadar`(0.1s, 편차 0, Owner 최대 1000 cm). 자식 순서: `bIsTooFar` Set/Both → Follow Owner `BTTask_MoveTo`(OwnerActor, 300 cm), `TargetEnemy` Set/Both → Selector(범위 Bool Set/Self → `BTTask_PetAttack`; 그 외 `BTTask_MoveTo`), Wait 0.5s. `BB_Pet`의 Object 키 `SelfActor`, `OwnerActor`, `TargetEnemy`, Bool `bIsTooFar`, `bInAttackRangeKey`, Vector `MoveTargetLocation`. 이 BT에는 커스텀 `BTTask_MoveToAttackPosition`과 `BTService_DetectEnemy`가 연결되어 있지 않다.
- **[VERIFIED]** Radar는 플레이어 `UEnemyDetectorComponent`의 약한 적 캐시에서 Pet 기준 XY 최근접을 선택. 플레이어 이탈 감지는 3D 거리, 사거리 판단은 XY 및 +30 cm 완충, 접근점 0.85×사거리와 Owner 반경 0.95×클램프, 50 cm 변경 때 갱신. Detector는 플레이어 중심 Enemy 오브젝트 Overlap, `ABaseEnemyCharacter`만 수집. `BTTask_PetAttack`은 BB Actor를 Combat에 넘기고 Tick에서 대상 교체, Abort에서 Clear. NavMesh 경로가 Guard 구역을 벗어나는지 확인하는 경로는 없다.
- **[VERIFIED]** Character BP 두 개의 `CharacterMesh0` CDO Mesh는 `/Game/FabAsset/SCK_Casual01/Models/Premade_Characters/MESH_PC_01`. 첫 BP는 SingleNode `/Game/Animations/ThirdPersonWalk`, 두 번째는 AnimationBlueprint 모드/AnimClass 없음. DA Mesh의 Polyart 디렉터리는 `/Game/FabAsset/MonsterForSurvivalGame/Mesh/Polyart/`. Mushroom, TurtleShell Mesh의 개별 Skeleton과 PhysicsAsset 의존성을 각각 확인했다. Mushroom/TurtleShell Mesh의 `get_referencers(includeMeshInfo=true)` 결과는 각각 소켓 0개다. Skeleton Editor에서 Mesh/Skeleton socket 범위는 P11에 다시 확인한다. `ThirdPersonWalk`는 `UE4_Mannequin_Skeleton`. 두 Polyart 계열의 Idle/Walk/Run/Attack01/GetHit/Die 클립은 각각 해당 Pet Skeleton 참조를 확인했다. **[UNVERIFIED]** Pet 전용 AnimBP·Montage, Skill Cast 클립과 런타임 재생은 확인되지 않았다. 후보 시퀀스는 P11에 기록했다.

### UI 및 외부 연동

- **[VERIFIED]** `UPlayerHUDWidget::InitializeWidget`은 Manager Added/Removed → PetSelection 재구성, PetSelected → PetDetail, PetItemReceived → 해당 Pet을 직접 `UpdatePetDetail`에 연결한다. PetDetail은 캐시 스탯과 소유 행 핸들로 Stat/Item Widget을 갱신한다. HUD는 구독 handle 관리/재초기화·종료 해제가 보이지 않는다. PetStatus는 아이콘·이름·선택 버튼, PetSelection은 목록 상자. PetItemSlot·Tooltip은 DT 행을 표시한다.
- **[VERIFIED]** WBP 조회에서 필수 BindWidget 충족 수는 PlayerHUD 7, PetDetail 2, PetStatus 3, PetSelection 1, LevelUpReward 5, ItemStore 7, LobbyPetSelection 1. 이는 도구의 구조 판정이다. HUD Canvas의 PetSelection/PetDetail, Detail의 Border→VerticalBox→HorizontalBox→Stat/Item, Status의 SizeBox→Button→HorizontalBox→아이콘·이름도 조회했다. HUD 트리에 표시된 기존 `GameStatusWIdget` 표기와 reflection의 `GameStatusWidget`은 서로 달라 도구 결과와 함께 기록한다. 이번 조사에서 Blueprint Compile 또는 UI 런타임 동작을 실행하지 않았다.
- **[VERIFIED]** `ADefaultPlayerController::PurchaseStoreItem`은 현재 선택한 보유 Pet, 상품, 비용을 검증한 뒤 `TrySpendGold`로 동기 골드 방송, sold/UI 확정, 마지막으로 `GiveItemToPet`. `ULevelUpRewardWidget::ExitButtonClicked`는 선택된 Pet·아이템을 같은 Manager로 전달하며 지급 결과와 무관하게 닫는다. `GetRandomItemData`는 현재 무기 추첨만 위임한다. ImGui 및 디버그 Actor의 부여·제거도 같은 Manager 또는 Item 경로와 GUID를 사용한다. 초기 개편에서 보상 아이템 풀과 상품 가격 정책을 유지한다.

## 3. 확인된 문제 및 기술적 위험

| 근거 | 영향 | 단계 |
|---|---|---|
| [VERIFIED] 스폰 반환 전에 Possess 가능, BP별 DA/BT 기본값이 다름 | [INFERRED] 요청 DA·Owner 준비 전 시작 또는 조건부 미시작. 중복 시작 요청은 코드에 존재. | P00, P01 |
| [VERIFIED] 무기 지급 때 목록 누적, 구 무기 선파괴, 실패 무반환, 구매 차감 선행 | [INFERRED] 잘못된 RowName·DA·스폰으로 기존 무기/골드 유실, UI 인벤토리 불일치. 정상 지급 2회로 목록 중복을 확인할 수 있다. | P02 |
| [VERIFIED] 캐시 조회가 캐시 구성에 의존하며 첫 Override는 배열 순서 의존. DA CritRate 50, 코드 비교는 단위 0~1 | [INFERRED] 실제 모든 기본타가 크리티컬이고 소유·해제 순서에 따라 Override가 바뀔 수 있다. | P02 |
| [VERIFIED] 속성 태그 미주입, 비발사체 피해의 HP 미반영, 비Pet 치명타 후 사망 처리 조기 반환, 풀 적 포인터 재사용 | [INFERRED] 스킬·DoT·환경 추가 시 귀속·보상·재사용 회귀가 발생할 수 있다. | P03~P05 |
| [VERIFIED] 시너지 태그 원본 누락, 완료 콜백 재평가 없음, SourceId 해제 없음 | 현행 경로로 발동이 누락된다. 별도 경로로 발동시킨 후 해제하면 보너스 잔류가 소스상 확정된다. PIE 재현은 P00/P06. | P00, P06 |
| [VERIFIED] 플레이어 중심 탐지와 공격 시작/취소가 BT 상태에 의존 | Guard·Focus·Recall 추가 시 서비스가 명령을 덮거나 늦게 취소할 수 있다. 개체 증가 시 서비스·Nav 재탐색·FX/풀 비용은 측정 필요. | P09, P11 |
| [VERIFIED] HP·Downed 실행 계약 없음, HUD 갱신 수명과 대상 필터 불명확 | 표시 갱신 중 잘못된 Pet을 보거나 중복 구독 가능. 전술의 Downed 차단은 실행 진입점에 함께 둔다. | P04, P10 |

## 4. 최종 권장 아키텍처

### 책임과 계약

| 소유자 | 최종 책임과 의존성 |
|---|---|
| `UPetManagerComponent` / 기존 `UActorComponent` | Player Pawn의 Pet 등록·소유 확인·라우팅. Actor 참조로 개별 대상을 지정하고 전체 명령은 유효 목록의 스냅샷으로 처리한다. 종 ID와 구별되는 런타임 GUID를 Pet에 1회 부여. 시작 무기까지 준비한 Pet만 Added 방송. 종료·파괴 정리는 한 번만 Removed 방송. |
| `APetCompanionCharacter` / 기존 `ACharacter` | DA, 종 ID, 인스턴스 ID, 준비 상태, 플레이어 참조, 외형 및 Alive/Downed 전이. 컴포넌트 준비와 AI 시작을 조정하고 마지막 피격·팀 검증을 수행. 팀 판단은 공격 Pawn과 소유 관계를 쓴다. Entity별 UI 이벤트는 변경 후 발행. |
| `UPetStatComponent` / 기존 `UActorComponent` | 기본·최종 스탯, Source별 modifier, 스탯 변경 배치, 런타임 CurrentHealth. 최대 HP는 파생 스탯. 기존 `CurrentHealth` enum/직렬화와 표시는 호환하되 시트 값은 초기 HP의 fallback 입력이고 modifier 연산에는 참여하지 않는다. |
| `UPetItemComponent` / 기존 `UActorComponent` | 한 무기 슬롯과 여러 Stat 인스턴스, 부여/제거 트랜잭션. 기존 목록 조회는 합성된 호환 뷰. 시너지 태그 스냅샷 집계, tier 활성 집합과 Source ID, 유효한 공격·스킬 설정 emit. 공속·스탯 변경 방송 전에 내부 목록이 일관된 상태에 도달한다. |
| `UPetCombatComponent` / 기존 `UActorComponent` | 장착 무기 Actor·풀 등록 수명, 발사당 공격 스냅샷, 타이머/대상/Focus, 기본타 이벤트 전달, 자동 스킬 실행·쿨타임·취소. AI/UI는 요청을 보내고 Combat이 최종 안전 조건을 검증한다. |
| `APetCompanionAIController` / 기존 `AAIController` | Possess/초기화 양쪽에서 호출할 준비 게이트, BlackBoard·BT 시작/정지, 현재 전술 명령/세대와 유효 대상·목적지 검증. 행동은 BT·Combat의 파생 상태. Blackboard는 실행용 반영본. |
| `UElementCombatComponent` / 기존 `UActorComponent` | 대상의 속성 저항과 공통 피해 수치 계산을 재사용. Enemy는 DA/DT의 기존 값, Pet은 Pet DA의 선택적 저항 맵. 회복은 별도 Health 경로. |
| `UCombatStatusEffectComponent` / 신규 `UActorComponent` | Enemy/Pet의 효과별 활성 인스턴스와 틱/만료, 소스·대상 세대·스택·정리. 독립 액터에 같은 수명 규칙을 적용하고 반복 Delegate를 줄인다. 느려짐 등 실제 변경은 대상이 제공하는 기존 스탯/이동 계약을 통해 적용한다. |
| `UPetActiveSkillDataAsset` / 신규 `UDataAsset` | Payload 종류, 평가·범위·시전·쿨타임, 피해/회복/버프 설정. 작고 고정된 실행 종류는 C++에서 처리한다. Pet DA와 시너지 DA가 참조하는 읽기 전용 정의. |
| `ABaseEnemyCharacter`, 무기, 발사체, 풀 | Enemy가 현재 HP·활성 세대·사망 처리와 RowName 통계를 소유. 무기/발사체는 공격 실행과 히트 전달. 풀은 활성화·반환만 담당하고 효과·전리품 선택은 각 소유자가 담당한다. |
| 공통 피격 Resolver·Effect Executor / P07 제안 | Resolver는 대상·세대 확인 후 피해 전 효과와 수신 경로를 조정한다. 수신자가 HP·저항·사망을 확정하고 풀 반환 전에 결과를 기록한다. Executor는 현재 공격의 OnHitEffects와 별도 EventEffects를 평가하고 신규 경로의 확률을 한 번 판정한다. |
| 무기 효과 준비·공격 런타임 / P07 제안 | 장착 준비가 효과 참조 전체를 검증·비동기 로드한다. 실제 소비자가 Lease를 보유한다. 멀티샷의 가변 확률 캐시는 공격 스냅샷과 분리하고, 장판은 틱마다 독립 확률 범위와 파생 예산을 사용한다. |
| UMG/Blueprint | UMG는 상태 표시·명령 전달. BT는 선택·취소 순서, DA/DT는 정의, AnimBP/Montage는 시각화. 승인 범위의 경험치·보상·상점 API는 유지하며 C++에서 실행/검증한다. |

### 주요 설계 선택

| 선택 | 비교와 권장안 |
|---|---|
| Pet 초기화 | Deferred spawn은 구성 전 입력을 줄 수 있지만 일반 `FinishSpawning`에서도 Possess/BeginPlay 순서를 통제해야 한다. 현재 일반 스폰과 배치 Pet을 유지하고 **멱등적 준비 게이트**를 택한다. Manager는 명시적 준비를 완료한 뒤 AI 시작을 요청한다. |
| 대미지 | 적에게 발사체를 역참조시키면 스킬·DoT·일반 Actor가 같은 계약으로 다루기 어렵다. UE `TakeDamage`와 값 스냅샷 `FCombatDamageEvent : FDamageEvent`를 사용한다. 프로젝트 내 고유 TypeID를 구현 직전 검증. 기존 `ApplyDamage`의 generic event는 Normal·환경/레거시로 수용. ProjectileHit와 direct/area 모두 동일한 경로로 들어가며 수신 Actor만 방어를 적용한다. |
| 일반 Actor | 신규 광범위 Interface와 자동 탐지를 추가하면 대상 범위가 크게 바뀐다. **Focus용 opt-in Actor Tag `PetAttackable` + `CanBeDamaged()` + 기존 UE Damage 처리**를 권장한다. 일반 Actor는 자체 HP와 `TakeDamage`/BP AnyDamage 및 Projectile 양방향 충돌을 갖추고, 기본 저항은 0이다. 적 전용 상태이상·보상·처치 proc은 기본 일반 Actor에 부여하지 않는다. 수신자가 HP를 관리하는 대상만 승인된 Focus 대상에 넣는다. |
| 체력 | 별도 PetHealthComponent는 적응·UI 경계를 분리하지만 기존 Stat의 MaxHealth와 동기화 지점이 늘어난다. Stat에 CurrentHealth를 별도 값으로 저장하고 Actor가 Alive/Downed 전이를 담당한다. 최대 HP 증가 시 현재값 보존, 감소 시 Max 이하로 clamp. Max 최소값은 살아 있는 종류에 양수를 요구한다. 은닉 상태나 외부 Damage 호출이 Downed를 해제하지 못하게 한다. |
| 시너지와 Source ID | 활성 시너지 ID는 DA의 `FPrimaryAssetId`, 런타임 modifier Source는 Pet별 활성 tier마다 GUID 한 개. 프레임/재평가마다 새로 발급하지 않는다. 상위 단계가 낮아지면 남은 수량으로 낮은 tier를 복원. 서로 다른 그룹의 스탯은 합성, 무기·공격 특성·스킬·Pet trait의 단일 변경 슬롯은 Priority 내림차순→같은 그룹 Threshold 내림차순→PrimaryAssetId 오름차순. 스킬 적용 대상은 원본 Pet/스킬 슬롯으로 제한하며 결과를 다시 시너지 입력으로 사용하지 않는다. |
| 무기 교체 | 현재 무기 선파괴 방식 대신 준비→커밋→통지. 실패한 DA/클래스/스폰/가격/소유 검증은 구 Actor, 슬롯 GUID, 타이머와 골드를 보존. 무기 DA는 공유 읽기 전용이며 유효 시너지 값은 Pet별 런타임 스냅샷으로 전달. |
| 상태이상 | PetCombat 안에서만 관리하면 적·풀 대상에 피해 만료와 조절 규칙이 흩어진다. 대상별 StatusEffectComponent 하나를 도입한다. P05 공용 상태 DA와 대상별 런타임 컴포넌트를 유지한다. P07에서 무기 상태 부여를 OnHitEffects의 ApplyStatus 바인딩으로 이전한다. |
| 액티브 | 별도 SkillComponent나 GAS는 이 규모의 1슬롯과 기존 Provider 경로에 관리 지점을 추가한다. Combat이 스킬 슬롯, 시전 snapshot/세대, `ReadyAt`을 보유. AI BT Service가 후보를 평가. 시전 채택 시 쿨타임이 시작되고 교체·취소 후에도 `ReadyAt` 보존이라는 정책을 권장한다. |
| 전술·BT | 전술 Component 신설은 Controller와 Blackboard 간 중복 상태가 늘어난다. Controller가 일회성 명령도 소유. 기존 `BT_Pet`/ `BB_Pet` 이름과 Follow 경로를 유지한 채 Recall 우선 분기와 Guard/Focus 조건을 확장한다. 에디터의 실제 노드 편집·저장은 BT Editor로 진행할 수 있다. |
| 제거 | 현재 삭제 승인 후보 없음. `Component/PetManager`, `AI/Pet/BTService_DetectEnemy`, `BTTask_MoveToAttackPosition`, `UPetProjectileItemDataAsset` 및 기존 provider/테스트 자산은 장기 후보. C++ 호출, BP 참조·파생, 독립 PIE 테스트를 조사한 별도 단계에서만 삭제 판단. 기존 Stat DA·Lightning/Wind 상품과 ID는 보존한다. |

### 데이터·수명·이벤트 흐름

1. Manager의 스폰 → Character의 명시적 DA/Owner/Providers/시작 무기 초기화 → Manager 등록 → Controller가 BB의 `OwnerActor`를 준비 → BT 시작 → Added. 배치 Pet은 DA/Owner를 어떻게 공급하는지 맵별로 조사하고, 확인된 공급 후 동일 게이트를 통과한다.
2. Item 준비·검증 → 인스턴스/무기 스냅샷 반영 → source batch/유효 시너지 반영 → 상태가 일치한 후 Stat·Item/Manager/UI 알림. 재진입은 커밋 범위에서 방지한다. 구 무기의 해제 뒤에도 진행 중 발사체에 필요한 payload는 동일 발사 스냅샷으로 보존한다.
3. BT 후보 → Combat 기본타/스킬 검증 → 공격 방식별 전달 → 공통 피격 Resolver(대상 검증, 공격자 속성·치명타 뒤 BeforeDamage) → 수신자의 방어·저항·HP → 풀 반환 전 결과 스냅샷 → 현재 공격의 OnHitEffects 및 확정 처치 평가. 기존 출처 귀속과 적 보상은 수신 경로에서 유지한다. 풀 적의 세대와 현재 활성 여부를 대상 snapshot에 포함한다. 동일 히트·사망은 한 번만 확정하며 다른 세대에 tick이나 on-kill 콜백이 적용되지 않는다.
4. Downed 우선 적용 → 이동/BT/Focus/basic/cast 취소 → HP/생명 이벤트 → UI/Anim. Manager/Item/잠재적 시너지 상태는 유지. 제거·EndPlay는 해제 경로로서 시전·공격·효과 timer/handler, weapon pool lease, BB 대상과 UI 구독을 정리한다.
5. 소유 UObject와 가동 중 정의는 `UPROPERTY(TObjectPtr/컨테이너)` 등 GC 추적되는 멤버에 둔다. 비소유 대상·구독 소유자·풀 세대의 Actor는 약한 참조로 두고 콜백에 세대/유효성을 확인한다. `FStreamableHandle`은 콜백 수명과 취소를 관리한다. 시너지는 공유 AssetManager 자산을 Pet 하나의 종료 때 전역 Unload하지 않는다. Blueprint 공개 기존 심볼과 BindWidget은 유지한다. 게임 스레드의 재진입을 시험하며 네트워크 복제는 별도 요구사항이다.

## 5. 전체 파일·애셋 변경 목록

아래 인덱스는 예정 범위다. 단계 표에서 구체적인 함수·필드·애셋을 확인한다. 디렉터리 집합은 명시된 파일 이름의 `.h` 및 `.cpp`를 뜻한다. 신규 패키지 이름은 단계 승인 때 정하며 기존 패키지와 충돌 여부를 검사한다.

| 작업 | 파일·애셋 | Phase |
|---|---|---|
| ADD | `S/Data/CombatDamageEvent.h`, `S/Data/CombatStatusEffectTypes.h`, `S/Component/CombatStatusEffectComponent.{h,cpp}`, `S/Data/PetActiveSkillDataAsset.h`, `S/Data/PetTacticTypes.h`, `S/AI/Pet/BTService_PetActiveSkill.{h,cpp}` | P03, P05, P08, P09 |
| ADD | 무기 효과 데이터·Resolver·Executor·회귀 테스트. 참조 그래프 검증·프리로드·Lease, Root 확률 캐시, Cascade 예산, 장판 등록부는 상세 파일 후보를 적용 | P07 M01~M03. 장판/구슬 Actor와 지속 FX는 해당 사례에서 검토 |
| MODIFY | BaseWeapon, BaseProjectile, PetCombat, Enemy 피해 결과, 기존 Weapon DA 5종의 상태이상 바인딩 | P07 M01~M04. 기존 Status DA와 DT RowName 보존 |
| ADD | `S/Tests/`의 단계별 회귀 파일. 상태이상·시너지·피해·전술을 위한 격리 픽스처. P08 스킬 DA 및 P11 Skeleton별 AnimBP/Montage는 신규 후보이며 정확 경로는 단계에서 확정 | P01~P11 해당 단계 표 |
| MODIFY | `S/Character/Pet/PetCompanionCharacter`, `PetCompanionAIController`, `S/Component/PetManagerComponent`, `PetStatComponent`, `PetItemComponent`, `PetCombatComponent` | P01, P02, P03, P04, P06~P11 |
| MODIFY | `S/Item/Weapon/BaseWeapon`, `FireWeapon`, `S/Item/Projectile/BaseProjectile`, `BulletProjectile`, `S/Subsystem/ObjectPoolSubsystem`, `ItemPoolSubsystem` | P01~P03 |
| MODIFY | `S/Component/ElementCombatComponent`, `S/Character/Enemy/BaseEnemyCharacter`, `S/Item/EnemySpawner`, `S/Data/{CombatTypes.h,PetBaseDataAsset.h,PetWeaponItemDataAsset.h,PetSynergyDataAsset.h}`, `Config/DefaultGameplayTags.ini` | P03~P08, P11 |
| MODIFY | `S/Core/DefaultPlayerController`, `S/Component/PlayerExperienceComponent`, `S/UI/{LevelUpRewardWidget,PlayerHUDWidget,PetDetailWidget,PetStatusWidget,PetSelectionWidget}`, `S/Component/Debug/DebugImGuiComponent`, `S/Item/PetItemDebugActor` | P02, P09, P10 |
| MODIFY | `/Game/Data/Pets/DA_Pet_Test_01`, `DA_Pet_Test_02`, `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_{Fire,Water,Ice}_01`, `/Game/Data/Synergies/DA_Synergy_Test_Fire` 데이터 설정과 신규 tier/skill 예시 | P02, P03, P06~P08, P11. 단계별 값 승인 필요 |
| MODIFY | `/Game/AI/Pet/BT_Pet`, `/Game/AI/Pet/BB_Pet`, `/Game/UI/PetDetail/WBP_PetDetailWidget`, `/Game/UI/PetSelectedWidget/WBP_PetStatusWidget` | P08~P10 |
| REMOVE | P02부터 중복 무기 레코드의 런타임 모델과 교체 시 구 Actor 정리. 파일/애셋 삭제 없음 | P02 |
| REUSE | `DT_Pet`, `DT_WeaponItem`, `DT_StatItem`, `DT_EnemyData`, Weapon/Projectile BPs, Lobby/WBP/디버그 진입점, Gameplay/Pool/Effect/EXP 경로, `PetTest` 검증 환경, Polyart 원본 | P00~P11 |

## 6. 단계별 로드맵

P01 이후의 단계는 성공한 선행 단계 상태에서 개별 실행한다. 이 문서에서 확정한 ID는 유지한다. 단계 상태 원본은 아래 표다.

| ID | 단계 | 우선순위 | 직접 선행 | 상태 | 완료 조건 요약 |
|---|---|---|---|---|---|
| P00 | 기준선과 재현 확보 | 필수 | — | COMPLETED | 대표 실행 경로·애셋·현행 결함의 재현과 결과 기록. |
| P01 | 초기화·해제 | 필수 | P00 | COMPLETED | 초기화 후 BT 1회 준비, 제거/여행에서 잔여 작업 0. |
| P02 | 무기 슬롯·Stat 기본 계약 | 필수 | P01 | COMPLETED | 단일 무기·실패 보존·Stat 자동 검증과 무기 제거·중복·상점 품절·레벨업 보상·Stat 원복 사용자 확인 완료. |
| P03 | 공격 속성·공통 피해 | 필수 | P02 | COMPLETED | UHT·빌드·자동 검증 6개 및 사용자 전투 로그·교체/제거·보상 회귀 확인 완료. |
| P04 | Pet 피격·Downed | 필수 | P03 | COMPLETED | 자동 검증 8/8 통과. Pet HP 감소·Downed 후 공격 중단 사용자 확인. |
| P05 | 상태이상 | 필수 | P04 | COMPLETED | 공용 효과 DA, 기간·스택·반환 정리, 자동화 및 화상 실전 확인. |
| P06 | 가역 시너지와 단계 | 필수 | P02 | COMPLETED | 자동화와 테스트 데이터 검증 통과. 사용자 수동 테스트에서 시너지 적용·추가·제거에 따른 스탯 변화 확인. |
| P07 | 공격 방식과 무기 효과 통합 | 기능 | P05, P06 | COMPLETED | M04 사용자 통과 판정. PIE 근거와 추후 재검증은 §18 참조. |
| P08 | AI 고유 액티브·무기 및 시너지 교체 | 기능 | P06, P07 공통 효과 계약 | COMPLETED | PowerShot·PoisonBurst·HealingField 및 Fire·Poison·E 무기 연동의 사용자 PIE 인수 완료. |
| P09 | 개별·전체 전술 | 기능 | P04, P08 | NOT_STARTED | 네 전술·Cancel·Abort, 일반 Focus, Downed 차단. |
| P10 | Pet HUD·명령 표시 | 통합 | P02, P06, P09 | NOT_STARTED | 선택 대상의 표시·명령, 수명·기존 보상 UI 회귀. |
| P11 | Pet별 애니메이션·전체 회귀 | 통합 | P07, P10 | NOT_STARTED | 두 Skeleton, 메시/모션·통합/패키징 검증과 측정. |

## 7. 단계별 상세 구현 계획

각 검증 표의 “실패” 조건은 단계 완료를 막는다. `Editor Build`는 UE 5.8.4의 `BornToEndureEditor Win64 Development` UHT/UBT, `PIE`는 격리 프로필의 로컬 단일 플레이어를 뜻한다. 테스트용 값과 애셋 변경은 해당 단계 Change Plan 승인에 포함한다. 아래 시그니처는 명시한 범위의 신규 제안이며, 기존 UFUNCTION과 Blueprint 핀 이름은 사전 참조 조사 후 보호한다.

### P00 — 기준선과 재현 확보

**목적·상태** — 기존 정상 경로와 결함의 기준선. 필수, 선행 없음, 현재 COMPLETED. 사용자 지정 최종 검증 범위를 기준으로 완료.

**기존 → 목표** — 2~3절의 읽기 전용 증거를 단일 실행 기록으로 연결한다. 기존 이슈를 재현했으면 최초 기대값과 실제값을 각각 남겨 후속 회귀와 구별한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Character/Pet/PetCompanionAIController.cpp`, `PetCompanionCharacter.cpp`, `S/Component/PetManagerComponent.cpp` | 스폰·초기화·제거 | 호출 순서, 결과, 대상 식별자 로그 | 같은 Pet으로 시점 비교 |
| MODIFY | `S/Component/PetCombatComponent.cpp`, `PetItemComponent.cpp` | 무기·아이템·시너지 | Actor 교체, 레코드 수, 시너지 집계·로드·전이 로그 | 재현 근거 확보 |
| REUSE | `/Game/Maps/MainLobby`, `/Game/Maps/PetTest`, `/Game/Maps/PetAITest_BP_CPP` | Lobby→Gameplay, 테스트 맵 | 승인된 PIE 경로 및 NavMesh, 배치 Pet 참조 확인 | 실제 진입점 확보 |
| REUSE | `/Game/Bluepinrts/BP_PlayerCharacter`, Pet BP 두 개, `/Game/AI/Pet/BT_Pet`, `BB_Pet` | Class Defaults, Owner·BB·Decorator | CDO와 실제 런타임 상태 비교 | 초기화 순서 구별 |
| REUSE | `/Game/Data/DataTableRow/DT_Pet`, `DT_StatItem`, `DT_WeaponItem`, `DT_EnemyData`, Manager/ImGui/상점/보상 | 기존 사용자 진입점 | 실제 행·스탯·구매·적 보상 표본 채집 | 비교 입력 고정 |

**C++·에디터** — 승인된 진단 로그를 사용한다. Output Log 또는 저장된 로그에서 `[P00]`으로 필터링한다. SpawnAndAddPet의 요청 행부터 등록된 Pet Actor 이름을 따라 OnPossess의 BT 호출·반환, InitializeFromDataAsset의 실제 Mesh, SetPlayerTarget의 실제 Owner를 비교한다. BT API 반환과 첫 Radar 실행 시점은 별도 관측값이다. 무기 반복 지급은 AddItem의 전체/무기 레코드 수와 InitializeDefaultWeapon의 이전 Actor 파괴 요청 결과/새 Actor 이름을 비교한다. BT Editor Runtime Debugger에서 실행 관측. 각 애셋은 읽기 전용 MCP로 최신 값 확인, PIE는 승인 후 에디터에서 수동 실행. 현재 열린 맵·dirty·BP2 체크포인트를 먼저 확인한다.

**절차** — ① 현재 소스·패키지·Bridge 및 맵 설정과 BP2 작업본 기준을 기록한다. ② Lobby에서 두 종을 각각 선택하고 별도 플레이에서 매니저 목록, Mesh, BB Owner 및 AI 호출 시점을 기록한다. ③ 기존 디버그 Grant/Remove, 상점, 레벨업, 적 처치, 범위 이탈·복귀를 실행한다. ④ 이 문서 진행 기록에 결함 재현 조건과 앞으로 사용할 테스트 환경을 적는다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 스폰 추적 | PIE, MainLobby→PetTest, 두 RowName 유효 | 두 세션에서 종 변경, 스폰–Possess–DA–BB–첫 Radar 시점 비교 | 종별 Mesh·Owner·시작 타이밍 증거가 있다. 순서·맵·대상 클래스 중 하나라도 관측 불가면 해당 기준선 미완료. |
| 아이템/시너지/전투 기준 | PIE, 소유 Pet·무기 상품·적 wave | 무기 연속 두 번, `Stat_Fire_01` 추가/제거, 거리 이탈, 적 처치, 상점·보상 기록 | 현행 결과와 3절 가설을 구별한다. 발동 자체가 막히면 Source 제거 결함은 소스 근거로 유지. 기존 정상 경로 누락은 실패. |
| 수명/표시 기준 | PIE, 디버그로 두 번째 Pet 등록, 플레이 중 | 다른 종의 목록/상세/아이템 변경과 Pet 제거, Stop PIE | HUD와 로그·풀 통계 기록. 기존 오류는 별도 증상으로 고정. |

**사용자 실행 결과 — 2026-11-28 KST** — MainLobby에서 Pet_02를 선택하여 PetTest 진입. 이동·거리 이탈 후 추적 확인 절차, 디버그 Stat 지급 및 빠른 중복 지급, 무기 지급 및 빠른 중복 지급을 수행했다고 보고했다. 아래 실행 증거는 사용자가 제출한 로그에서 확인했다.

| 항목 | 관측 결과 | 판정과 후속 연결 |
|---|---|---|
| Pet_02 초기화 | 같은 Actor BP_PetCompanionCharacter2_C_0에서 OnPossess의 RunBehaviorTree 호출결과=1 → 시작 Fire 무기 등록 → DA_Pet_Test_02 및 TurtleShell_SK 적용 → SetPlayerTarget의 실제Owner 일치 및 RunBehaviorTree 호출결과=1 → 목록 1개 등록 | 요청 DA 적용·OwnerActor 설정 전에 첫 BT 시작 API 호출 성공이 확인됐다. 첫 Radar 실행 시점과 실제 BT 재시작 여부는 미확인. P01 준비 게이트의 재현 근거. |
| Stat 인스턴스 | Stat_Attack_01, Stat_Attack_02, Stat_AttackSpeed_01 각각 1회와 Stat_Berserk_01 4회. 각 GUID가 다르고 무기 수는 1 유지, 전체 수는 1→8 | Stat 7개 레코드 생성 확인. 최종 공격력·공속 수치와 빠른 지급의 재진입 안전성은 이 로그로 판정하지 않는다. P02 계산 검증 필요. |
| 무기 중복 | 시작 Fire 1개 뒤 Water 1회와 Fire 4회 지급. 이전 Actor C_0~C_4의 Destroy 반환값=1, 새 Actor는 C_1~C_5. 무기 레코드는 1→6, 전체 레코드는 최종 13 | Actor 교체 요청은 수행됐고 과거 무기 레코드가 누적되는 결함 재현. 최종 구성은 Stat 7개와 무기 레코드 6개. 동시 생존 Actor 수·실제 파괴 완료는 별도 관측 필요. P02 단일 슬롯 범위. |
| 시너지 로딩·태그 | 시작 무기 지급 때 평가 생략 후 DA 1개 로드. 추가 테스트에서 Stat_Fire_01 지급으로 전체 12→13, 이후 16까지 증가해도 DA보유아이템=0, 태그종류=0 | 사용자도 디버그 시너지 증가 실패를 관측. AddItem이 LoadedData를 채우지 않고 CheckAndUpdateSynergies가 LoadedData만 집계하는 현재 소스와 일치한다. 활성 자체가 막혀 보너스 철회는 미재현. DT_StatItem 및 DA_Synergy_Test_Fire에 사용자 변경이 있어 현재 FireSet 값은 향후 P06 시작 시 다시 조회한다. |
| 발사체 풀 수명 | 사용자 관측으로 Pet 제거 후 무기 발사체 풀 잔류. 무기 교체 시 BP_ArrowProjectile 풀은 제거되지만 BP_BulletProjectile 풀은 잔류 | P01 무기 Actor 종료·등록 해제, P02 교체 시 임대 균형, P03 클래스 공유/진행 중 탄 정책의 회귀 입력. Bullet에 남은 다른 사용자나 중복 등록 여부는 미확인. |
| 이동·복귀 | 사용자 추가 관측: 게임 시작 후 Pet Radar → Wait → 거리 이탈 → Follow Owner → 행동 후 Wait | 사용자 관측으로 비전투 Follow 복귀 및 대기 전환 기준선 확인. 첫 Radar와 DA 초기화 사이의 정확한 시점, 거리·소요시간은 미측정. |
| 상점 지급 | 사용자 추가 테스트에서 상점 지급 정상 보고 | 지급 경로의 사용자 확인 기록. 골드 차감·실패 처리·레벨업 보상·HUD 제거 후 수명은 별도 확인 대상. |
| 추가 선택·복귀 | 사용자 최종 확인: Pet 선택 후 진입·거리 이탈·복귀 정상, 현재 Owner는 항상 플레이어 | 이번 확인에 별도 Owner 로그는 제공되지 않음. 동작 정상 보고와 기존 초기화 로그 증거를 함께 보존. |
| 다중 Pet HUD | 사용자 최종 확인: 이상 없음 | 선택·상세의 다중 Pet 기준선 사용자 확인 완료. |
| 전투·레벨업 보상 | 사용자 최종 확인: 이상 없음 | 기존 처치·레벨업 보상 경로의 기준선 사용자 확인 완료. |
| PIE 종료·재시작 | 사용자 지시에 따라 수행하지 않고 종료 | 미실행. P00 완료 범위에서 제외, P01 수명 검증에서 재계획. |
| 제거 테스트 | 사용자가 테스트 완료 및 HUD에서 Pet 제거 정상 보고. RemovePet 로그는 목록제거=1, 남은수=0, 파괴결과=1 | Pet 목록 감소·Destroy 요청 성공·HUD 반영 확인. 추가 사용자 테스트에서 Stat 지급 시 증가, 제거 시 감소하여 원복 확인. Pet 제거 후 발사체 풀이 남는 현상도 사용자 관측으로 기록한다. |

**최종 완료 판정 — 사용자 확인** — Pet 선택 후 게임 진입·거리 이탈·복귀, 다중 Pet HUD, 전투·레벨업 보상은 사용자 테스트에서 정상 확인했다. 상점 지급, Stat 지급·제거에 따른 원복, Pet 제거와 HUD 반영도 앞선 사용자 결과로 확인했다. 항상 플레이어가 Owner로 지정되는 현재 구성에서 이번 추가 테스트의 별도 Owner 로그는 제공되지 않았다. 기존 Pet_02 로그의 실제 Owner 일치 관측을 유지하며 새로운 초기화 시점 증거를 추가로 가정하지 않는다.

사용자는 PIE 종료·재시작 테스트를 수행하지 않고 P00을 마무리하도록 지정했다. 해당 항목을 이번 P00 완료 범위에서 제외하고 미실행으로 기록한다. 첫 Radar의 정확한 초기화 대비 시점과 BT 재호출 효과는 P01, 무기 레코드 누적은 P02, 시너지 집계 누락은 P06, Pet 제거·무기 교체 후 풀 잔류는 P01/P02/P03의 수정·회귀 검증에 연결한다. 플레이 세션 종료 정리·재시작 검증은 P01 수명 검증에서 다시 계획한다. P00은 현재 정상·결함 기준선 확보와 사용자 지정 검증 범위의 결과 기록을 완료하여 COMPLETED로 전환한다.

**풀 잔류 원인 검토** — [VERIFIED] 현재 PetCombatComponent.EndPlay에는 장착 무기 Actor의 Destroy 호출이 없다. FireWeapon.EndPlay에서 해당 발사체 클래스의 RemovePoolActor를 호출한다. ObjectPoolSubsystem.InitializePoolForClass는 호출마다 UsePoolCount를 증가시키고 RemovePoolActor는 감소 뒤 양수이면 풀을 유지한다. [INFERRED] Pet 제거 때 무기 종료 경로 누락은 잔류 증상과 일치한다. Bullet만 남는 차이는 클래스별 등록/해제 횟수, 다른 유효 무기의 공유, BP 추가 초기화·종료 호출 여부를 비교해야 확정할 수 있다. 동일 Bullet 클래스를 사용하는 무기로 교체한다면 풀 유지 자체는 가능한 결과다. 향후 P01/P02 검증에서 다른 사용자 0, 다른 사용자 존재, 같은 클래스 교체, 서로 다른 클래스 교체를 구분해 비교한다.

**제거 테스트 진입점 — 소스 확인** — 아이템 지급 Actor 창과 별도로 플레이어의 종합 디버그 패널(System Debug Panel)에서 펫 & 동료(Pets) 탭을 연다. Pet 목록의 작업 열에 있는 펫 제거 버튼은 DrawPetInfo → Manager.RemovePet을 호출한다. Pet 행 선택 후 하단 아이템 탭의 각 인스턴스 액션 열 제거 버튼은 DrawPetInventory → Manager.RemoveItemFromPet을 호출한다. Config/DefaultImGui.ini의 입력 토글은 Alt+Q이다. 패널이 전혀 없으면 플레이어 인스턴스의 UDebugImGuiComponent 및 BeginPlay 등록 로그를 확인한다. 아이템 이름이 이름 미제공(DataAsset 없음)으로 보여도 GUID와 펼친 Modifier로 대상을 구별할 수 있다. Stat 한 개 제거 후 GUID·개수·스탯/HUD 반영, 마지막으로 Pet 제거 후 목록·선택/상세·무기/풀 상태를 확인한다. 경로는 현재 소스 기준이며 이번 응답에서 UI 실행은 수행하지 않았다.

**위험·복구** — 에디터의 독립 작업본을 저장하거나 컴파일해 기준을 바꾸면 관측이 오염된다. 승인된 검증 세션만 종료하며 Dirty/CDO가 바뀌면 원인을 먼저 확인한다. **완료** — 대표 결과·미재현 조건·PIE 경로가 기록되고 다음 단계에서 비교 가능하다.

### P01 — 초기화·해제

**목적·상태** — Manager 생성과 배치 Pet의 준비 순서 단일화. 필수, P00, 현재 COMPLETED. 빌드·자동화와 사용자 수동 테스트 결과를 합산하여 완료.

**기존 → 목표** — 2절의 자동 Possess와 초기화 순서 문제를 해결한다. 일반 스폰을 유지하고 완전한 초기화 전에는 BT가 가동되지 않게 한다. Manager는 성공할 때만 등록·방송하며 Remove·외부 Destroy·맵 종료에서도 정리한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Character/Pet/PetCompanionCharacter.{h,cpp}` | `BeginPlay`, `InitializeFromDataAsset`, `SetFollowOwner`, `BindComponentDelegates`, `EndPlay`, `GetIcon` | 준비/실패 반환, 멱등 구독, 약한 Follow Pawn, 종료 해제, 행 조회 guard | 첫 BT의 초기 데이터 및 안전한 수명 |
| MODIFY | `S/Character/Pet/PetCompanionAIController.{h,cpp}` | `OnPossess`, `SetPlayerTarget`, `SetAndRunBehaviorTree`, `OnUnPossess`, `TryStartPetAI` | 초기 BB의 Owner 선반영, single start, unpossess clear | BP 진입점과 재호출 호환 |
| MODIFY | `S/Component/PetManagerComponent.{h,cpp}` | `SpawnAndAddPet`, `RemovePet`, `HandlePetDestroyed`, `EndPlay` | 생성 검증·실패 정리, 인스턴스 ID와 등록 세대, 제거 통지 단일화 | 동기 이벤트와 취소 안전성 |
| MODIFY | `S/Component/PetCombatComponent.{h,cpp}`, `S/Item/Weapon/FireWeapon.{h,cpp}` | `InitializeDefaultWeapon`, `EndPlay` | 시작 무기 성공 여부 확인, 무기와 타이머·FX·partial pool 정리 | Actor 및 풀 참조 유실 방지 |
| MODIFY | `S/Component/PetItemComponent.{h,cpp}` | `TryAddStarterWeapon`, `AddItem`의 무기 호출부 | 시작 무기 준비 결과를 Character에 반환하고 성공 때만 레코드 추가 | 등록 전에 스폰 실패 회수 |
| REUSE | `/Game/Bluepinrts/BP_PetCompanionCharacter`, `BP_PetCompanionCharacter2`, `/Game/AI/Pet/BP_PetCompanionAIController`, `/Game/Maps/PetTest` | 클래스·기본 DA/BT·배치 경로 | 현재 BP API/기본값으로 각각 검증 | 사용자 애셋 보호 |

**C++ 명세** — Character 신규 내부 계약 `bool TryInitializePet(FName RowName, UPetBaseDataAsset* Data, APawn* FollowPawn, const FGuid& InstanceId)`, `bool IsPetReady() const`, `FGuid GetPetInstanceId() const`. 기존 초기화 진입점은 Blueprint 참조가 있으면 호환 wrapper로 유지한다. private `bPetReady=false`, `bInitializing=false`, `bEndingPlay=false`, `FGuid PetInstanceId`(초기 무효), `TWeakObjectPtr<APawn> FollowPawn`, `FDelegateHandle` 2개. 람다는 `HandlePetMoveSpeedChanged(EPetStatType,float)` UObject 바인딩으로 교체. Manager용 Controller 내부 `bool TryStartPetAI()`는 현 Pawn/Owner/DA/BT 및 Blackboard 키를 검증한다. private `TWeakObjectPtr<APawn> StartedPawn`과 `UPROPERTY(Transient) TObjectPtr<UBehaviorTree> StartedTree`로 중복 방지. `SetAndRunBehaviorTree`는 요청 대체 BT를 저장하되 같은 게이트를 지난다. `UFUNCTION() void HandlePetDestroyed(AActor* DestroyedActor)`는 Manager 소유 목록 변경에만 방송한다. `bool TryInitializeDefaultWeapon(const FWeaponItemDataRow&)`를 내부 호출에 사용하고 기존 노출 함수의 유지 필요성을 확인한다. Item 내부 `bool TryAddStarterWeapon(FItemDataHandle Item)`은 실제 장착 성공 뒤 소유 레코드를 추가하며, P02에서는 공용 지급 트랜잭션으로 위임한다. 시작 무기 준비는 타깃 또는 BT 없이 공격 타이머를 예약하지 않는다. 추가 모듈 없음.

**에디터 명세** — 변경 계획 없음. 실제 배치 Pet이 Owner를 공급하는지 BP Graph와 Map Details에서 확인한다. 배치/테스트 호출자가 필요로 하는 호환 변경이 생기면 그 BP/맵을 별도 계획으로 승인받는다.

**절차** — ① Character의 준비/종료 계약과 아이콘 실패 처리를 구현한다. ② Blueprint 호출과 native Possess의 BT 실행을 같은 게이트 뒤로 옮긴다. CDO 임시 DA로 실행하는 경로는 차단한다. ③ Manager에서 Spawn 후 요청 DA, Stat, Provider, Mesh, StartWeapon, Owner를 준비한다. 필요 시 Actor/Pawn의 Instigator를 플레이어로 지정하고 무기·발사체의 Instigator는 Pet으로 유지한다. ④ 리스트 추가와 Destroy 구독 후 AI 시작 처리. 실패 시 등록 취소·Destroy, Added/Removed 미방송. 배치 테스트가 실제로 owner를 늦게 할당하면 저장 후 해당 시점에 다시 게이트를 평가한다. ⑤ 명시 Remove에서는 구독 해제→목록 제거→Destroy/정리→필요한 방송. world teardown에서 UI 재호출 금지.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 초기화 1회 | Editor Build + PIE, BP2 CDO DA는 Pet 01 | Lobby에서 Pet 02 선택, 지연 Owner/재호출, 배치 Pet 비교 | 최종 Mesh/DA/Stats/Owner 준비 후 BT 1회. 첫 서비스 tick의 null/구 DA 사용 또는 중복 구독은 실패. |
| 실패 원자성 | PIE, 시험 전용 없는 DA/무기/Mesh/BT 및 class 입력 | 각 조건 하나씩 실패시킨 후 스폰/구독/풀 상태 기록 | 잘못된 필수 입력에 목록·무기 잔존과 성공 방송 없음. P00에서 유효한 무기·외형 구성은 정상 동작. |
| 수명 회귀 | PIE, 진행 중 공격과 여러 Pet | 비소유 Remove, 실제 Remove, 외부 Destroy, 다시 스폰, 맵 전환 | 소유 Pet만 명시 제거. 종료 뒤 타이머·무기·소유 구독 없음. Removed 및 외부 Destroy 통지가 유효 Pet당 한 번. |

**위험·복구** — 배치 Pet의 Blueprint 호출이나 Mesh fallback 정책이 다르면 P00의 테스트 자산부터 재확인한다. 구독·BP API가 깨지면 P01 변경과 승인된 픽스처만 복구. **완료** — UHT/UBT, 위 세 테스트, 실제 두 종 비주얼 Mesh 경로와 기존 이동/공격 회귀가 통과.


#### P01 구현 보완 명세

아래 내용은 사용자 승인한 P01 개정 범위를 반영한다. 기존 표와 함께 적용한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Item/Weapon/BaseWeapon.{h,cpp}` | `TryInitializeWeapon` | 기존 초기화 호출의 성공 결과 반환 | 준비 실패 전파 |
| MODIFY | `S/Item/Weapon/FireWeapon.{h,cpp}` | `TryInitializeWeapon`, `RegisteredProjectileClass`, `InitializeProjectilePool`, `ReleaseProjectilePool`, `SetProjectileClass` | 실제 획득한 클래스만 해제, 같은 초기화의 등록 재사용 | 공유 풀 참조 균형 |
| MODIFY | `S/Component/PetCombatComponent.{h,cpp}` | `ShutdownCombat`, `bShuttingDown`, 공격 진입점 | 무기·타이머·대상·Provider 정리, 준비 전 공격 차단 | 수명과 재진입 안전 |
| MODIFY | `S/Subsystem/ObjectPoolSubsystem.{h,cpp}` | `GetPoolUseCount`, 등록·해제 로그 | 클래스 참조 수와 Actor 수 조회·기록 | 공유 유지와 누수 구별 |
| ADD | `S/Tests/PetLifecycleTests.cpp` | `FPetLifecycleTest::RunTest` | 격리 Game World와 메모리 복제 DA/DT로 검증 | 실패 입력 수동 반복 축소 |

UE-MCP로 MainLobby, PIE 종료, 미저장 패키지 0개 및 BP2의 DA_Pet_Test_01 기본값을 확인했다. 관련 Character/Controller/Weapon BP EventGraph에는 활성 실행 경로가 없었다. 이번 구현은 애셋을 편집하지 않는다.

#### P01 테스트 진행 가이드

**현재 검증 결과 — 2026-11-28 KST**

| 검사 | 실제 결과 | 판정·범위 |
|---|---|---|
| UE 5.8.4 UHT/UBT | BornToEndureEditor Win64 Development 최종 빌드·링크 성공 | 첫 빌드의 지역 변수 Mesh 충돌과 무기 타입 include 누락은 수정 후 재빌드 성공 |
| 수명 자동화 | BornToEndure.Pet.P01.Lifecycle Success, errors=0, warnings=14. 경고는 의도적으로 잘못된 입력을 준 실패 처리 케이스 | 첫 실행의 격리 월드 AI System 누락과 실패 Blackboard 정리 오류를 수정하고 재실행 성공 |
| 초기화·재호출 | 두 종·요청 Mesh·Owner·GUID, 준비 전 BT 미실행, Owner 지연 후 시작, 재초기화 아이템/풀 중복 없음 확인 | 사용자 수동 확인으로 로비 선택 후 외형·거리 이탈 시 Follow·범위 내 Wait 전환 확인 |
| 종료·공유 풀 | 참조 2→1 공유 유지, 클래스 교체·외부 Destroy·Owner 종료 뒤 참조/Actor 0, Added=3·Removed=2 확인 | 사용자가 다중 Pet 무기 변경 지급 후 디버그 창의 풀 제거 확인 및 공격 중 PIE 종료·재진입 이상 없음 보고 |
| 코드 검사 | git diff --check, 변경 파일의 UTF-8 BOM·CRLF·파일 문서 확인 | 사용자 수동 결과 수신 완료, P01 COMPLETED |
| 엔진 시작 로그 | 기존 EnemyDataRow/ItemDataRow/WeaponItemDataRow의 필드 초기값 미지정 LogClass Error 관측 | P01 수명 테스트는 Success. 해당 데이터 구조체 수정은 이번 범위에 포함하지 않음 |

실행 로그는 Saved/Logs/P01Automation.log, 자동화 보고서는 Saved/Automation/P01/index.json에 있다. 테스트가 끝난 뒤 새 빌드로 일반 Editor를 다시 열어 ready 상태까지 확인했다. 아래 수동 검증 가이드는 사용자 테스트 결과 수신 후에도 회귀 검증용으로 유지한다.


**최종 사용자 확인 — 2026-11-28 KST** — 다중 Pet에 무기를 변경 지급할 때 디버그 창에서 해당 오브젝트 풀 제거를 확인했다. 로비 선택 후 게임 진입 시 Pet 외형, 플레이어와 거리 이탈 시 Follow 및 허용 범위 도착 후 Wait 전환이 정상이다. 공격 중 PIE 종료·재진입에서 별도 이상이 없다고 보고했다. 이 결과는 사용자 수동 관측이며 추가 실행 로그나 클래스별 수량은 제공되지 않았다. 참조 2→1→0 및 최종 Actor 잔류 0의 수치는 기존 자동화 결과를 근거로 유지한다.

P01의 초기화·해제 구현, UHT/UBT·링크, 격리 수명 자동 검증 및 사용자 수동 결과를 확인하여 COMPLETED로 판정한다. 무기 인벤토리 레코드 누적·교체 실패 원상 보존은 P02, 시너지 태그 집계는 P06, 진행 중 발사체 보존 정책은 P03에서 다룬다. 기존 데이터 구조체 초기값 미지정 LogClass Error 기록도 유지한다. P02 이후 단계는 요청 전까지 NOT_STARTED다.

**로그 필터** — Output Log에서 `[P01]`을 검색한다. 같은 Pet 이름과 GUID로 다음 순서를 비교한다.

1. `SpawnAndAddPet 스폰 요청`과 `OnPossess`
2. 준비 전 `TryStartPetAI 시작 대기`
3. `TryInitializePet 데이터 준비 완료`
4. `SetPlayerTarget Owner 반영`
5. `TryStartPetAI 시작 결과 성공=1`
6. `SpawnAndAddPet 등록 완료 Added=1`

반복 확인 호출에는 `기존 실행 재사용 재시작=0`이 나와야 한다. 신규 Pet의 GUID는 서로 다르다. BT 성공 로그는 API 결과이며 실제 이동·공격은 수동 묶음에서 확인한다.

**자동 검증** — Editor 빌드 후 Session Frontend의 Automation에서 `BornToEndure.Pet.P01.Lifecycle`을 1회 실행한다. 명령행 Automation도 같은 테스트를 실행한다. 원본 DA/DT를 저장하지 않고 격리 월드에서 두 종, Owner 지연, 초기화 재호출, 무기 재설정, 비소유 제거, 외부 Destroy, Owner 종료, 무효 DA/Mesh/BT/시작 무기/발사체/클래스 및 공유 풀 균형을 검증한다. 의도한 실패 입력의 Warning은 케이스 기록이며 최종 Automation 성공 여부를 확인한다. 자동화는 UMG 시각 검증을 포함하지 않는다.

| 수동 묶음 | 실행 절차 | 완료 판정 |
|---|---|---|
| 1. 두 종 생성·행동 | 로비에서 Pet_01 선택 후 진입·거리 이탈·복귀·적 공격. 로비로 돌아가 Pet_02로 같은 절차 수행 | 요청 DA/Mesh·Owner 일치. 준비 완료 이전 BT 성공 없음. 첫 시작 성공, 반복 호출은 재사용. 두 종 이동·공격 정상 |
| 2. 공유·교체·제거 | 한 세션에 디버그로 Pet 추가. Bullet 사용 2마리에서 1마리 제거. 남은 Pet의 Fire→Water→Fire 교체, Stat 지급·제거와 HUD 확인 후 마지막 Pet 제거 | 참조 2→1에서 공유 유지, 마지막 해제 시 참조 0·Actor잔류 0. 클래스별 교체 참조 수, Stat 원복·HUD 정상 확인. 무기 레코드 누적은 P02 기준선으로 기록 |
| 3. 종료·재진입 | 장착·공격 중 Stop PIE 후 로비 PIE 재시작, Pet 선택·진입 | 종료 크래시 없음. ShutdownCombat의 타이머/대상/무기 정리, Manager 종료 UI방송=0. 새 세션의 새 GUID와 정상 풀 등록 |

**풀 로그 판독** — `InitializeProjectilePool`과 `ReleaseProjectilePool`의 무기 Actor·발사체 클래스·참조 전후·Actor 수를 함께 본다. 같은 클래스의 다른 무기가 있으면 `공유 풀 유지`가 정상이다. 마지막 해제에서는 `풀 제거 완료`, 참조 0, Actor잔류 0을 확인한다. 기존 마지막 사용자 해제 시 활성 탄도 제거하는 정책을 유지하며, 진행 중 탄 보존은 P03에서 검증한다.

**실패 자료** — 수동 묶음 번호, Pet 행/이름/GUID, 실제 증상과 해당 `[P01]` 구간을 기록한다. 공유 풀 이상이면 같은 클래스 사용 Pet 수, 교체 전후 무기, 참조 수와 Actor 수를 함께 남긴다. 실패 묶음을 수정 후 재실행하고 실제 검증 결과를 진행 기록에 반영한다.

### P02 — 무기 슬롯·Stat 기본 계약

**목적·상태** — 장착·인벤토리·골드 일치와 계산 단위 확정. 필수, P01, COMPLETED. 승인된 구현·자동 검증과 사용자 수동 테스트 결과를 합산하여 완료 판정한다.

**기존 → 목표** — 지급 실패·기존 슬롯 유실·무기 중복을 제거한다. Stat 인스턴스 GUID는 유지하고 Stat 변경은 한 번의 배치로 반영한다. 레벨업·상점·디버그는 같은 성공 계약을 사용한다.

무기 후보 준비 → 인벤토리·장착 확정 → 변경 통지 순서로 처리하며 실패 시 기존 장비를 보존한다. 상점은 구매 중 골드를 예약하고 지급 실패 시 예약 금액과 판매 상태를 복구한다.

#### PetItemComponent
담당: `UPetItemComponent`, `FPetItemInstance` · 목적: 단일 무기 슬롯과 다중 Stat 소유 확정

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `FPetItemInstance.SynergyTags` | `UPROPERTY FGameplayTagContainer` 선언; 지급 시 태그 snapshot 보관 |
| 추가 | `EquippedWeaponItem` | private `TOptional<FPetItemInstance>`, 초기 empty; 무기 최대 하나 보관 |
| 추가 | `OwnedStatItems` | private `UPROPERTY TArray<FPetItemInstance>`, 초기 empty; Stat 인스턴스 분리 |
| 추가 | `bItemMutationInProgress` | private `bool=false`; 동기 재진입 차단 |
| 추가 | `RebuildOwnedItems()` | `void` 선언·정의; Stat와 장착 무기를 호환 조회 목록으로 합성 |
| 추가 | `TryAddItem(FItemDataHandle, FGuid&)` | `bool` 선언·정의; 검증·준비 후 확정하며 실패 output GUID 무효화 |
| 추가 | `TryRemoveItem(const FGuid&)` | `bool` 선언·정의; 보유 GUID만 제거하고 무기·스탯 동기 반영 |
| 수정 | `TryAddStarterWeapon` | 공용 지급 호출; 시작 장비에도 동일 검증 적용 |
| 수정 | `AddItem`, `RemoveItem` | 성공 반환형 API를 호출하는 기존 호환 wrapper 유지 |
| 수정 | `OwnedItems`, `LastAddedInstanceId` | 완성 조회 뷰와 마지막 성공 GUID만 반영; 실패 상태 보존 |
| 제거 | `WeaponItemDataHandle`, `ActiveStatModifiers` | 중복 무기 필드와 수정자 소유 제거; 슬롯·StatComponent로 권위 집중 |
| 수정 | `AddStatModifier`, `RemoveStatModifiersBySource`, `GetStatModifiers` | StatComponent Source API로 위임; 기존 DA·디버그 호출 호환 |
| 수정 | `CheckAndUpdateSynergies` | 수정자 수 조회를 포워딩 getter로 변경; 기존 진단 로그 유지 |
| 수정 | `@file`, `@brief`, 메서드 계약 | 소유·실패·조회 역할 설명 정리; 변경 동작과 문서 일치 |

#### PetCombatComponent
담당: `UPetCombatComponent` · 목적: 구 무기를 유지한 후보 준비와 공격 주기 제어

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `PreparedWeapon` | private `UPROPERTY(Transient) TObjectPtr<ABaseWeapon>`, 초기 null; 후보 GC 수명 보장 |
| 추가 | `PrepareWeapon(const FWeaponItemDataRow&)` | `ABaseWeapon*` 선언·정의; 데이터·초기화·부착 실패 시 후보만 회수 |
| 추가 | `CommitPreparedWeapon(ABaseWeapon*)` | `void` 선언·정의; 슬롯 반영 후 장착 교체와 구 Actor 파괴 |
| 추가 | `UnequipWeapon()` | `void` 선언·정의; 대상·공격 중단 후 장착 Actor 정리 |
| 수정 | `TryInitializeDefaultWeapon` | 준비·확정 API 호출; 기존 시작·호환 API 보존 |
| 수정 | `ShutdownCombat` | 남은 후보 Actor 정리; 종료 중 준비 자원 누락 방지 |
| 수정 | `StartAttack`, `OnAttack`, `ExecuteAttack` | 공속 0 발사 거부; 직접·타이머 공격에 같은 경계 적용 |
| 수정 | `OnStatChanged`, `RefreshAttackTimer` | 공속 0 정지·양수 복구 재시작; 0 나눗셈 방지 |
| 수정 | `BuildAttackInfo` | 치명타 확률 [0,1] 제한; 데이터와 Combat 확률 단위 일치 |
| 수정 | `@file`, `@brief`, 계약·로그 | `[UPetCombatComponent] [P02][함수]` 결과·주기 기록; 추적 가능성 확보 |

`BaseWeapon.TryInitializeWeapon`, `FireWeapon.TryInitializeWeapon` 및 풀 등록·해제는 P01 구현을 재사용하며 P02 추가 수정은 없다.

#### PetStatComponent
담당: `UPetStatComponent` · 목적: Source별 수정자 권위와 완성된 스탯 snapshot

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `ActiveStatModifiers` | private `TArray<FStatModifier>`, 초기 empty; 수정자 권위 보관 |
| 추가 | `bStatMutationInProgress` | private `bool=false`; 통지 중 Source 중첩 변경 차단 |
| 추가 | `ReplaceModifiersForSource(const FGuid&, TConstArrayView<FStatModifier>)` | `void` 선언·정의; 유한·enum 검증 후 한 Source를 배치 교체 |
| 추가 | `RemoveModifiersForSource(const FGuid&)` | `void` 선언·정의; Source 전체 제거로 정확 원복 |
| 추가 | `GetStatModifiers() const`, `IsApplyingModifiers() const` | `const TArray<FStatModifier>&`, `bool` 인라인 조회; 기존 제공자·재진입 검증 연결 |
| 추가 | `BuildFinalStatSnapshot() const` | `TMap<EPetStatType,float>` 선언·정의; 개별 조회 이력과 무관한 전체 결과 생성 |
| 수정 | `InitializeBaseStats`, `InvalidateCache` | 기본값과 캐시 재설정; 초기 snapshot 누락 방지 |
| 수정 | `GetFinalStat`, `GetFinalStats` | Add·Mul 뒤 마지막 Override, 유한·비음수·확률 제한 및 전체 캐시 제공 |
| 수정 | `RecalculateStat` | 변경한 결과만 통지; 전체 Source 배치와 조회 계약 호환 |
| 수정 | `CachedFinalStats`, `bCacheDirty` | 완성 snapshot을 통지 전에 저장; UI·Combat 동일 결과 조회 |
| 수정 | `@file`, `@brief`, 계약·로그 | Source·수정자 수·변경 통지 수 기록; 계산 결과 진단 |

#### PetStatTypes.h
담당: `FStatModifier` · 목적: 효과 출처 ID의 의미 명시

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `SourceId` 주석 | 아이템·시너지 공통 출처와 일괄 제거 설명; Source 권위 일치 |

#### PetCompanionCharacter
담당: `APetCompanionCharacter` · 목적: 최종 스탯을 공격 범위에도 반영

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `GetAttackRange() const` | `float` 선언·정의로 이동해 최종 AttackRange 반환; 고정 500 제거 |

`GetFinalStats`, 이동 속도 Delegate 바인딩은 기존 진입점을 유지하고 변경된 StatComponent 결과를 사용한다.

#### PetManagerComponent
담당: `UPetManagerComponent` · 목적: 소유 검증과 성공 결과 전달

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `TryGiveItemToPet(APetCompanionCharacter*, FItemDataHandle)` | `bool` 선언·정의; 소유 Pet의 지급 성공만 기존 Delegate 방송 |
| 추가 | `TryRemoveItemFromPet(APetCompanionCharacter*, const FGuid&)` | `bool` 선언·정의; 실제 제거 성공만 기존 Delegate 방송 |
| 수정 | `GiveItemToPet`, `RemoveItemFromPet` | 성공 반환형 API 호출; 기존 Blueprint API 보존 |
| 수정 | 계약·로그 | `[UPetManagerComponent] [P02][TryGiveItemToPet]` Pet·행·GUID 기록; 실제 지급 확인 |

#### ItemPoolSubsystem
담당: `UItemPoolSubsystem` · 목적: 잘못된 테이블·행 요청의 안전한 실패

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `GetItemDataRowByID` | 올바른 typed getter 호출; 검증 경로 통일 |
| 수정 | `GetStatItemDataRowByID`, `GetWeaponItemDataRowByID` | DT·RowStruct·행 이름 검증 및 null 반환; 지급 전 실패 판정 |

#### PlayerExperienceComponent
담당: `UPlayerExperienceComponent` · 목적: 구매 실패 시 차감 복구와 중복 소비 방지

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `TrySpendGoldForPurchase(int32, TFunctionRef<bool()>)` | `bool` 선언·정의; 비용 예약·콜백 결과 확정 후 환불 또는 Gold 방송 |
| 추가 | `bGoldPurchaseInProgress`, `bGoldNotificationPending` | private `bool=false` 각각 선언; 중복 소비 차단과 구매 중 보상 통지 보류 |
| 수정 | `TrySpendGold` | 구매 중 호출 거부; 예약 금액의 중복 소비 방지 |
| 수정 | `OnEnemyKilledHandler` | 구매 중 추가 Gold도 보존하고 확정 후 통지; 환불로 보상 유실 방지 |
| 수정 | 계약·로그 | `[UPlayerExperienceComponent] [P02][TrySpendGoldForPurchase]` 성공·비용·잔액 기록; 차감 결과 확인 |

#### DefaultPlayerController
담당: `ADefaultPlayerController` · 목적: 실제 지급 성공과 상점 판매 상태 일치

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `PurchaseStoreItem` | 구매 콜백에서 판매 예약·TryGive 호출 및 실패 복구; 성공만 MarkSold 적용 |
| 수정 | `PurchaseStoreItem` 로그 | `[ADefaultPlayerController] [P02][PurchaseStoreItem]` 성공 Pet·상품·비용 기록; 상점 결과 확인 |

#### LevelUpRewardWidget
담당: `ULevelUpRewardWidget` · 목적: 보상 성공 후 종료와 중복 수령 방지

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `bRewardClaimed`, `bRewardInProgress` | private `bool=false` 각각 선언; 재클릭·동기 재진입 차단 |
| 수정 | `InitializeWithLevelUpData` | 보상 수령 상태 초기화; 새 보상 지급 허용 |
| 수정 | `ExitButtonClicked` | TryGive 성공 시 입력 복구·닫기, 실패 시 DescriptionText 안내와 선택 유지 |
| 수정 | `TextBlock.h`, `@file`, `@brief`, 로그 | 안내 텍스트 include 및 역할·P02 결과 기록; 실패 UX 진단 |

#### DebugImGuiComponent
담당: `UDebugImGuiComponent` · 목적: 제거 결과를 실제 반환값으로 표시

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `DrawPetInfo` | TryRemoveItemFromPet 결과 사용; 목록 길이 추정 제거 |

#### PetItemDebugActor
담당: `APetItemDebugActor` · 목적: 지급 결과를 실제 반환값으로 표시

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 수정 | `GiveItem` | TryGiveItemToPet 결과 사용; 실패도 명확히 표시 |

#### DA_Pet_Test_01
담당: `UPetBaseDataAsset` · 목적: 첫 Pet의 확률 단위 정정

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 설정 | `BaseStats.BaseValues[CriticalRate]` | `/Game/Data/Pets/DA_Pet_Test_01` 값 50→0.50; 저장·재조회 확인 |

#### DA_Pet_Test_02
담당: `UPetBaseDataAsset` · 목적: 둘째 Pet의 확률 단위 정정

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 설정 | `BaseStats.BaseValues[CriticalRate]` | `/Game/Data/Pets/DA_Pet_Test_02` 값 50→0.50; 저장·재조회 확인 |

#### PetItemStatTests.cpp
담당: `FPetStatContractTest`, `FPetItemTransactionTest` · 목적: 실패·경계 자동화로 수동 테스트 축소

| 작업 | 대상 | 변경·이유 |
|:---:|---|---|
| 추가 | `FPetStatContractTest.RunTest(const FString&)` | `bool` 정의; Add·Mul·Override·Source·cache·NaN·확률 경계 검증 |
| 추가 | `FPetItemTransactionTest.RunTest(const FString&)` | `bool` 정의; 슬롯·실패 보존·공유 풀·골드·재진입·공속0·실제 발사 검증 |
| 추가 | 테스트 등록·include·`@file`·`@brief` | `WITH_DEV_AUTOMATION_TESTS` 격리 등록; 제품 실행과 분리 |

- 실패 검증은 복제 DT·DA와 격리 월드만 사용한다. 원본 행·WBP·지도·설정은 변경하지 않는다.
- `BornToEndure.Pet` 자동 검증으로 P01 수명과 P02 두 계약을 함께 실행한다. 실제 상점·보상 입력과 HUD 육안 판정은 아래 수동 세 묶음으로 확인한다.
- 시너지 태그 snapshot만 보관하며 집계·활성·해제 개편은 P06, 진행 중 발사체 보존 정책은 P03 범위다.

**C++ 명세** — Item private `TOptional<FPetItemInstance> EquippedWeaponItem`(empty, 행/태그/ID만 포함), `TArray<FPetItemInstance> OwnedStatItems`, `bool bItemMutationInProgress=false`. native `bool TryAddItem(FItemDataHandle Item, FGuid& OutInstanceId)`, `bool TryRemoveItem(const FGuid& InstanceId)`. 실패 시 output GUID 무효. 반영 이후에 `OnItemRemoved(FGuid)` 및 기존 Manager `OnPetItemReceived(APetCompanionCharacter*)`. `GetOwnedItems`/ImGui 등 직접 배열 사용자를 확인하고 반영용 읽기 뷰를 유지한다. Combat native `ABaseWeapon* PrepareWeapon(const FWeaponItemDataRow& Row)`, `void CommitPreparedWeapon(ABaseWeapon* PreparedWeapon)`, `void UnequipWeapon()`. 준비 중 후보를 강하게 붙잡고 실패 시 Destroy, 무기 없음에서는 공격 중단. 기존 P01 시작 함수는 동일 교체 경로로 위임한다.

Stat private `TArray<FStatModifier> ActiveStatModifiers`로 modifier 권위를 옮기고 Item의 조회 포워딩은 사용처가 있으면 유지한다. `void ReplaceModifiersForSource(const FGuid& SourceId, TConstArrayView<FStatModifier> Modifiers)`, `void RemoveModifiersForSource(const FGuid& SourceId)`, `TMap<EPetStatType,float> BuildFinalStatSnapshot() const` 계약. Source별 배치 결과를 먼저 계산하고 실제 값 변경만 `OnStatChanged` 통지. 현재 additive/multiplicative 수식은 유지. Override는 마지막 부여 Source가 우선하며 같은 Source 교체는 기존 위치를 유지한다. 제거 뒤 재부여는 새로운 부여 순서다. 확률 [0,1], 속도/길이/체력은 입력 유한성 검증. Notice 없는 초깃값과 빈 행도 HUD에 표시 가능. 이번 단계에서는 실시간 HP 도입 전 `CurrentHealth`의 표시 계약 유지. 추가 모듈 없음.

Manager native `bool TryGiveItemToPet(APetCompanionCharacter* TargetPet, FItemDataHandle Item)`, `bool TryRemoveItemFromPet(APetCompanionCharacter* TargetPet, const FGuid& InstanceId)`. 기존 노출 함수는 wrapper. 골드에는 native `bool TrySpendGoldForPurchase(int32 Amount, TFunctionRef<bool()> CommitPurchase)` 계약. 소유·가격·골드를 검증한 뒤 골드를 예약하며, 콜백 안에서 무기를 준비하고 소유·장착을 확정한다. 차감부터 결과 확정까지 소비 재진입을 차단하고, false이면 예약 골드·sold flag를 복구하며 아이템 상태 변화를 남기지 않는다. 골드/아이템/스탯/UI 성공 이벤트와 구 무기 Destroy는 성공 snapshot이 확정된 뒤 발행한다. 기존 `TrySpendGold`의 호출·이벤트 계약은 유지한다. Item은 목록과 최종 Stat/장착을 먼저 확정한 뒤 통지한다. 골드 이벤트는 지급 콜백 확정 뒤 방송하며, 지급 중 발생한 별도 전투 Gold 보상도 보존한다.

**에디터 명세** — 두 Pet DA의 클래스 `UPetBaseDataAsset`과 초깃값을 MCP readback으로 확인. 저작 도구와 저장 권한 확인 후 승인된 DA 값만 적용. 상점·보상 WBP Binder 구조는 유지. 보상 실패 시 창과 선택 유지, 승인된 표시 경로로 이유 전달. Stat 보상 확률 풀 확대는 별도 결정.

**절차** — ① DT 조회와 Stat 계산 단위를 확정한다. ② Item/Combat의 준비, 검증, 무기 교체, GUID·Stat 커밋을 연결한다. ③ Manager 결과를 상점/보상/디버그에 연결한다. ④ DA 값 조정 후 두 종의 확률 단위와 상점·보상 경로를 비교한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 슬롯·원자성 | Editor Build + PIE, 무기 2개 및 실패 픽스처 | 정상 연속 교체·같은 무기 재지급·활성 GUID 제거·과거 GUID 제거; 불량 Row/DA/Class/Owner 재시도 | 장착과 목록 항상 0/1, 실패 전후 구 무기/Gold/sold/알림 동일. 풀 클래스 교체 중 다른 Pet 발사 회귀 없음. |
| 계산 | 단계 테스트, 동일 입력·고정 RNG/경계 | Add/Mul/Override와 Source 제거, 조회 전후 캐시·0 Speed, Crit 0/0.5/1 | 결과와 snapshot이 결정적, 기존 Move/Attack 반영. 2개 DA의 0.50 단위 혼용 및 중복 방송은 실패. |
| 실제 진입점 | PIE, 골드 충분/부족, 2 Pet, 레벨업 | 선택 Pet 다른 쪽 구매, 무효 상품, 보상 재시도, Gold 콜백 재진입 | 지급 성공만 차감·sold·닫기, 올바른 Pet 갱신, 예약/차감 중복 없음. 실패 후 기존 입력 모드 유지. |

#### P02 구현·검증 기록

- **구현** — 단일 무기 슬롯과 기존 조회 뷰, 준비 실패 시 구 장착 보존, 활성 GUID 제거, StatComponent Source 권위·완성 snapshot, 마지막 부여 Override, 공속0 정지·복구, 구매 환불·중복 소비 차단, 성공 보상만 닫기, 디버그 성공 반환 연결. 기존 Blueprint 함수·WBP·상품 행 ID와 보상 추첨 풀을 유지한다.
- **실행** — UE 5.8.4 `BornToEndureEditor Win64 Development` 컴파일·링크 성공. 생성된 reflection 코드에서 `FPetItemInstance.SynergyTags` 반영 확인. `BornToEndure.Pet` Automation 최종 3/3 Success, errors=0. `P01.Lifecycle` warnings=12, `P02.ItemTransaction` warnings=8, `P02.StatContract` warnings=1. 경고는 의도한 불량 입력 거부와 기존 정상 발사 Warning 로그를 포함한다. 리포트 `Saved/Automation/P02/index.json`, 로그 `Saved/Logs/P02Automation.log`.
- **수정 후 재검증** — 첫 실행의 ItemTransaction은 공속 복구 뒤 같은 엔진 프레임에 TimerManager를 두 번 Tick한 fixture 때문에 1개 assertion 실패. 설치 엔진의 프레임 중복 Tick guard 확인 후 테스트에서 다음 프레임을 명시하도록 수정하고 재빌드·전체 3개 테스트를 재실행하여 모두 통과했다. 해당 수정은 제품 타이머 동작을 바꾸지 않는다.
- **데이터** — MCP로 두 DA의 `BaseStats.BaseValues`를 저장하고 readback 확인. CriticalRate만 50→0.50, 다른 15개 값 유지. 두 DA는 재시작한 자동 테스트 프로세스에서도 0.50 조회 성공. Stat_Crit_01 행의 CriticalRate=0.08(8%p)·CriticalDamage=0.20도 읽기 전용으로 비교하여 단위 일치 확인. 기존 사용자 변경 6개 파일의 SHA-256 작업 전후 일치 확인.
- **제한** — 테스트 등록 전 발생하는 기존 EnemyDataRow·ItemDataRow·WeaponItemDataRow 기본값 미지정 `LogClass Error`는 P01과 동일하게 남아 있다. 실제 상점 버튼·sold 표시, 보상 창 입력 복구, HUD 육안 비교·다중 Pet 공격은 이번 자동 검증에 포함하지 않았으며 아래 수동 테스트로 남긴다. 이번 단계의 별도 WBP 컴파일·PIE 실행은 하지 않았다.

#### P02 수동 테스트 — 한 세션, 세 묶음

사전 조건: 로비에서 Pet을 선택해 진입하고 디버그 창을 연다. 다중 Pet 확인을 위해 기존 디버그 추가 기능으로 한 마리를 더 준비한다. Output Log에서 `[P02]`를 필터링한다.

| 테스트 | 간단한 절차 | 원하는 결과 |
|---|---|---|
| 1. 무기 슬롯·풀 | 같은 Pet에게 Fire→Water→Fire 지급 후 같은 Fire를 빠르게 여러 번 지급. 마지막에 현재 무기 GUID 제거. 다른 Pet 상태도 확인 | 무기 목록은 항상 최대 1개, 제거 후 0개·공격 중단. 다른 Pet 장비·공격 유지. 공유 풀은 사용자가 남으면 유지, 마지막 사용자 제거 시 정리 |
| 2. Stat·HUD | 지급 전 공격력·공속·이속 기록 → Stat 아이템 지급 → 같은 아이템 빠르게 추가 → 지급한 GUID를 하나씩 제거 | 지급 수만큼 수치 반영, 제거 시 단계별 감소 후 기준값 복귀. HUD와 디버그 수치 일치. 초기 치명타 확률 내부값 0.50 |
| 3. 상점·보상 | 골드 충분 상태에서 두 번째 Pet을 선택해 1회 구매·연타 → 골드 부족 상태 구매 → 전투 레벨업 보상 선택·확정 연타 | 선택 Pet만 갱신, 성공 구매만 1회 차감·판매 완료. 부족 시 장비·골드 유지. 보상은 1회 지급 후 닫히고 게임 입력 복귀 |

보고는 `1 정상/증상, 2 정상/증상, 3 정상/증상`으로 충분하다. 실패 항목에만 `[P02]` 로그를 첨부한다. 불량 데이터·과거 GUID·NaN·Source 계산·공속0·구매 실패 환불/재진입은 자동 검증으로 맡기므로 수동 재현을 요구하지 않는다. 현재 상점·레벨업 보상 풀은 기존 무기 중심 구성을 유지한다.

#### P02 사용자 수동 테스트 결과·완료 판정

2026-11-28 KST 사용자 보고 및 추가 확인 기준이다. 아래 항목은 사용자 확인이며 에이전트가 별도로 PIE를 실행한 결과가 아니다.

| 항목 | 사용자 확인 결과 | 판정 |
|---|---|---|
| 무기 제거 | 무기 제거 시 공격 중단 확인 | 정상 |
| 무기 중복 지급 | 같은 무기를 중복 지급해도 무기 1개 유지 확인 | 정상 |
| 상점 구매 | 무기 구매 후 해당 상품 품절 표시 확인 | 정상 |
| 레벨업 보상 | 추가 답변으로 1회 지급·화면 종료 정상 확인 | 정상 |
| Stat 지급·제거 | 추가 답변으로 지급·제거 시 수치 원복 정상 확인 | 정상 |

기존 UE 5.8.4 Editor 빌드·링크 성공 및 P01/P02 Automation 3/3 Success(errors=0)에 위 결과를 합산하여 P02를 COMPLETED로 판정한다. 이번 보고에는 골드 부족 구매·연타별 차감 횟수·다중 Pet 선택 격리·HUD 수치 대조의 개별 관측 결과가 별도로 제공되지 않았으므로 수동 통과로 확대 기재하지 않는다. 실패 환불·재진입·공유 풀 등 기존 자동 검증 결과와 실제 상점·보상 사용자 확인을 구분하여 유지한다. 기존 startup LogClass Error와 P06 시너지 집계 과제는 그대로 남으며 P03 이후는 NOT_STARTED다.

이번 반영은 결과·상태 문서만 수정했으며 C++·애셋 변경, 추가 빌드·Automation·PIE 실행은 하지 않았다.

**위험·복구** — 기존 UI가 `OwnedItems` 순서를 가정하면 호환 뷰로 확인한다. DataAsset이 CDO에 재기록되면 저장 전 Diff. 실패 시 P02의 코드·두 DA 값·fixture만 복구하고 P01 smoke 재실행. **완료** — 모든 테스트와 기존 아이템 뷰·상점·보상 경로 통과.

### P03 — 공격 속성·공통 피해

**목적·상태** — 공격 source를 유지한 값 스냅샷, 저항, 피해 수신 계약. 필수, P02, COMPLETED. 2026-11-28 승인 구현·자동 검증과 사용자 제출 로그·수동 결과를 합산하여 완료 판정한다.

**기존 → 목표** — 발사체에 묶인 적 피해 계산을 direct/area/DoT에 열고 기존 발사체, pool, RowName 기반 보상을 유지한다. 초기 여섯 속성 사용. 기존 Lightning/Wind ID와 상품은 호환하며 신규 콘텐츠의 기본 태그 범위는 정해진 여섯 가지다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| ADD | `S/Data/CombatDamageEvent.h` | `FCombatDamageEvent`, `FCombatDamageContext`, `FCombatTargetRef` | UE DamageEvent 하위 타입, 발사 맥락과 대상 세대 | 발사체 역참조 제거 |
| MODIFY | `S/Data/CombatTypes.h`, `S/Data/PetWeaponItemDataAsset.h`, `S/Component/PetCombatComponent.{h,cpp}` | `FPetAttackInfo`, 새 `AttackElement`, `BuildAttackInfo`, `ExecuteAttack`, `OnAttack` | 속성/원천 스냅샷, 타깃 유효·팀·사거리 검증 | 동일한 공격 계약 |
| MODIFY | `S/Item/Weapon/FireWeapon.{h,cpp}`, `S/Item/Projectile/{BaseProjectile,BulletProjectile}.{h,cpp}`, `S/Subsystem/ObjectPoolSubsystem.{h,cpp}` | 발사·피격·반환 게이트·pool class release | 준비 전 충돌 방지, 세대 기반 1회 처리, 풀 임대 후 정리 | 재사용·무기 교체 일관성 |
| MODIFY | `S/Component/ElementCombatComponent.{h,cpp}`, `S/Character/Enemy/BaseEnemyCharacter.{h,cpp}` | 저항 초기화/계산, `TakeDamage`, Entity 활성·세대, `HandleDeath` | generic 피해 수용, 생존/킬 분기와 귀속 1회 보존 | 기존 EXP/Gold/통계 회귀 차단 |
| MODIFY | `S/Item/EnemySpawner.cpp` | `SpawnEnemy` | 활성 요청·데이터·좌표·보상 준비 후 전투 허용. 중도 실패 시 반환 | 준비 전 풀 세대의 피격 방지 |
| MODIFY | `Config/DefaultGameplayTags.ini` | Normal/Poison/Bleed Element tag | `Combat.Element.Normal`, `.Poison`, `.Bleed` 추가 | 명시적 여섯 속성 |
| MODIFY | `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_01`, `DA_Weapon_Water_01`, `DA_Weapon_Ice_01` | `AttackElement` | 이름에 대응하는 태그. 기존 Lightning/Wind asset은 Normal 기본 적응 | 대상 저항 설정 |
| REUSE | `/Game/Bluepinrts/BP_RifleWeapon1`, `BP_BulletProjectile`, `BP_ArrowProjectile`, `/Game/Data/DataTableRow/DT_EnemyData`, `DT_WeaponItem` | 클래스·피격 프리셋·저항·상품 | 변경 전 읽기 및 회귀 | 실제 기존 공격 유지 |

**C++ 명세** — `FCombatDamageContext`의 런타임 필드: 공격 ID `FGuid`, weak source Actor/Controller, `FName SourcePetRowName`, `FGuid SourcePetInstanceId`, `FGameplayTag Element`, 공격 기원 enum, 타깃의 weak Actor + 풀 활성 세대. `FCombatDamageEvent`는 프로젝트 상수 `ClassID`, `GetTypeID() const`/ `IsOfType(int32) const`, const context를 갖고 `TakeDamage` 호출 스택에서 사용한다. generic UE BP/환경 피해는 Normal. `UElementCombatComponent::CalculateDamageWithElementResistance(float BaseDamage, const FGameplayTag& ElementTag) const` 유지, 비유한 입력·태그 실패 규칙과 저항 [0,1] 제안, 결과는 양수 피해로 제한. `ABaseEnemyCharacter` private `uint32 ActivationGeneration=0`, `bool bEnemyActive=false`, `bool bCombatDataReady=false`, `bool bDeathHandled=false`와 getters. 활성/비활성에서 가드와 세대를 먼저 반영. `bool MarkEnemyCombatReady()`는 스포너가 데이터·위치·필수 등록을 마친 뒤 호출한다. 기존 배치 Enemy는 P00에서 확인한 기본값 경로로 준비 상태를 복원한다. 동일 객체가 재스폰되면 이전 명령/DoT와 분리한다. `TakeDamage`에서 현재 활성, damageable, 양수, source/target 계약 확인, 저항 적용, HP clamp → 유효 Pet source만 타입 통계 → 치명 처리. 사용자 확정으로 Non-Pet 환경/레거시 치명타는 Enemy를 비활성화하고 OnEnemyKilled 보상 이벤트를 방송하지 않는다. EXP·Gold·Pet 처치 통계는 지급하지 않는다.

`AttackElement`는 `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)`인 단일 `FGameplayTag`, 비어 있으면 Normal. `FPetAttackInfo`에 context를 붙이고 기존 필드/표시 사용처를 유지한다. `ABaseProjectile`은 `void ResetProjectileContext()`, 발사 세대와 impact guard. `OnProjectileHit`는 필터→컨텍스트 snapshot→`TakeDamage`→결과 처리→풀 반환을 한 번. Pool class 마지막 사용자 해제 후 진행 중 탄은 반환 때 정리, 대기 탄은 즉시 정리하는 계약. Enemy 풀 활성화 경로의 기존 순서 영향을 피하기 위해 준비 전 충돌 대책은 Projectile 내부에서 gate한다. 사용자 확정으로 두 Pet DA의 기존 Fire/Ice/Wind/Poison/Bleed 보너스 10/20/30/40/50을 0.10/0.20/0.30/0.40/0.50으로 통일한다. 기본 공격력 × 치명타 배율 × (1 + 해당 속성 보너스) × (1 - 저항)을 적용한다. WaterDamageBonus는 기존 enum 끝에 추가하며 미설정 값은 0, Normal은 보너스 0이다. Wind/Lightning 상품의 무기 속성 미설정은 Normal로 적응한다. 추가 모듈 없음.

**에디터 명세** — 기존 상품 RowName/가격 보존. P03 검증에서 Poison/Bleed는 테스트 입력으로 제공하며 상시 상품 추가는 미정. 일반 Focus용 테스트 Actor는 P09에서 지정한다. DA/DT는 읽기 전용 스키마로 확인 후 변경 도구를 단계마다 검증. `BP_ArrowProjectile`의 CDO 충돌 설정을 런타임에서 재검증하고 변경이 필요하면 별도 승인.

#### P03 승인 구체 계약

`FCombatTargetRef::Capture(AActor*)`와 `IsCurrent() const`는 weak 대상과 활성화 세대를 검증한다. `FCombatDamageContext`는 AttackId, SourceActor/SourceController weak 참조, SourcePetRowName, SourcePetInstanceId, Element, Origin, Target을 값으로 보관한다. `ECombatAttackOrigin`은 BasicAttack/Direct/Area/DamageOverTime을 구분한다. `FCombatDamageEvent`는 불변 Context를 보유하고 ClassID=0x42544503, 생성자·GetTypeID·IsOfType으로 기본 UE 이벤트와 구분한다. 새 파일은 CombatDamageEvent.h/.cpp다.

Enemy의 private 상태는 ActivationGeneration=0, bEnemyActive/bCombatDataReady/bEnemyDataInitialized/bDeathHandled/bDamageInProgress=false, AppliedAttackIds(empty)이다. public bool TryInitializeEnemy(const FEnemyDataRow&, const FWaveDifficultyValues&)와 bool MarkEnemyCombatReady(), bool IsCombatReady() const, uint32 GetActivationGeneration() const를 추가한다. 기존 InitializeEnemy는 wrapper로 유지하고 ResolveDamage(float,const FGameplayTag&), HandleDeath(bool bGrantPetReward)로 내부 계약을 변경한다. SetHitInfo·CurrentHitInfo는 제거한다. 활성화·비활성화·EndPlay에서 세대를 무효화하고 BeginPlay의 배치 적은 기본값 검증 후 준비한다. 피해는 실제 HP 감소량으로 귀속하며, 거부한 피해는 0을 반환한다. 동일 공격 ID·이전 세대·재진입·준비 전 피해는 거부하고, 사망 payload는 복사해 방송 뒤 세대가 바뀌었으면 이전 반환을 진행하지 않는다. DelegateBindng는 중복 구독을 막는다. OnAttackBeginOverlap/AttackPlayer/ResetAttack도 준비 상태를 검사한다.

Projectile의 private 상태는 ActivationGeneration=0, bProjectileActive=false, bImpactHandled=true이다. public bool TryFireProjectile(const FProjectileData&,const FPetAttackInfo&,const FVector&), void ResetProjectileContext(), private void ReturnToPool(uint32 ExpectedGeneration)을 추가한다. 생성·BeginPlay·Activate에서는 충돌과 자동 이동을 끄고, 발사 문맥과 이동·수명 타이머 준비 뒤 충돌을 허용한다. 기존 FireProjectile는 wrapper다. 수명 타이머는 발사체 세대를 캡처하며 Deactivate/EndPlay에서 타이머·소유자·타깃·유도·공격 정보를 초기화한다. Bullet.OnProjectileHit은 부모의 공통 처리로 위임한다. 원래 표적의 재사용 명중은 거부하고, 다른 적 실제 명중은 그 적의 현재 세대로 전달한다. 아군 피해는 거부한다. Bullet의 빈 DamageType은 엔진 기본값으로 처리하며 BP 자산은 수정하지 않는다.

Pool의 private RetiringPoolClasses는 Transient TSet<TSubclassOf<AActor>>이며 CleanupReleasedPool(TSubclassOf<AActor>)를 추가한다. RemovePoolActor의 발사체 마지막 임대 해제는 대기 탄만 제거하고, ReturnPoolActor에서 돌아온 마지막 탄까지 정리한 뒤 풀을 삭제한다. RequestPoolActor는 반환 대기 클래스를 거부하며 InitializePoolForClass 재등록 시 대기를 취소한다. 비발사체의 기존 해제 정책은 유지한다.

기존 코드 변경은 BaseWeapon.InitializeWeapon의 AttackElement 저장·GetAttackElement 조회, PetCombat의 IsValidAttackTarget(AActor*) const와 SetAttackTarget/StartAttack/OnAttack/ExecuteAttack 검사·BuildAttackInfo snapshot·SpawnWeapons 전달, FireWeapon.OnAttack 발사 실패 후보 회수, ElementCombat 초기화 맵 Reset·유한성 및 [0,1] 저항 검사, EnemySpawner.SpawnEnemy 준비 완료/실패 반환, BaseEnemyAIController.OnPossess 준비 검사, BTService_PetRadar.TickNode 준비 후보 필터, BTTask_PetAttack.ExecuteTask/TickTask 무효 대상 종료다. 추가 include·파일/계약 주석·[ExactClassName] [P03][함수] 한국어 로그도 각 소유 파일의 승인 범위다. CombatTypes.FPetAttackInfo.DamageContext와 PetWeaponItemDataAsset.AttackElement(EditDefaultsOnly,BlueprintReadOnly)를 추가한다.

설정 변경은 DefaultGameplayTags.ini의 Normal/Poison/Bleed 태그, /Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_01·DA_Weapon_Water_01·DA_Weapon_Ice_01의 AttackElement, /Game/Data/Pets/DA_Pet_Test_01·DA_Pet_Test_02의 다섯 기본 보너스 비율이다. 클래스·행 이름·가격·지도·Blueprint 그래프는 유지한다.

새 PetDamageTests.cpp의 FCombatElementTest/FPetDamageLifecycleTest/FPetProjectilePoolTest.RunTest(const FString&)는 각각 속성·저항/공통 피해와 세대·보상/발사체와 풀 수명을 검증한다. 기존 PetItemStatTests.FPetItemTransactionTest.RunTest는 준비된 적 fixture와 사거리·현재 타깃을 사용하도록 수정하고 공속0·치명타 경계 검증을 유지한다. Editor 정상 종료 → UE5.8.4 전체 빌드 → 재실행해 승인 DA 저장·재조회 → Editor 종료 후 P01/P02/P03 Automation → 정상 Editor 재실행 순서를 승인 범위에 포함한다.

**절차** — ① 공용 context 및 수신 저항 계약. ② Enemy의 활성·피해·사망 이관과 SpawnEnemy 완료 게이트를 연결한다. ③ Combat→Weapon→Projectile의 필드와 반환 처리, 사거리·활성 검증. ④ 태그/DA 적용과 타깃·속성·보상 회귀. 새 코드와 진행 중 탄의 구 payload가 섞이는 Editor 환경은 Stop PIE 후 검증.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 피해 수치 | Editor Build, 단위 테스트, `Test_1` 저항 및 기본 100 | Fire/Water 100, Normal·빈 태그·Poison/Bleed 테스트, 빈 저항으로 재초기화 | 90/10/100과 설정값 일치, 비유한·과대 저항에서 회복 효과 없음. 재초기화 잔류는 실패. |
| 출처/세대 | PIE, 두 Pet과 재사용 적, 기본타/직접 피해 픽스처 | 발사 중 무기 교체·적 반환/재사용, 동일 hit 중복, 비Pet 치명타 | 활성 적의 유효 hit 1회. 구 세대에 피해 없음. Pet 보상 한 번, 기존 타입별 합산 유지. |
| 기존 전투 | PIE, Fire 및 Arrow 계열 상품과 NavMesh | 멀어짐/굴절 장애물/재발사·타깃 변경·Hit VFX 관찰 | 유효 적 명중/FX와 플레이어 정상 플레이. 아군 피해·공속/스폰 풀 이상은 실패. |

#### P03 구현·검증 기록

- **구현** — 공통 피해 이벤트·값 문맥·대상 세대, 무기 속성 및 해당 보너스, 준비 완료 후 적 충돌/AI 허용, 공통 피해·실제 HP 감소 통계·Pet 사망 보상 1회, 비Pet 처치 무보상, 발사체 준비 전/중복/이전 세대 명중 및 타이머 차단, 진행 중 탄 반환까지 풀 유지 구현. 같은 클래스 재등록 시 반환 대기를 취소한다. Blueprint 그래프·지도·상품 ID/가격·모듈 의존성 변경은 없다.
- **빌드** — 설치 UE 5.8.4로 UHT 성공(16개 생성 파일 갱신), BornToEndureEditor Win64 Development 컴파일·링크 성공. 신규 자동화와 Arrow 명중·사망 콜백 세대 보완 후 최종 빌드도 성공했다. git diff --check 통과, 수정 C++의 UTF-8 BOM·CRLF·파일 역할 문서 확인.
- **자동 검증** — 새 프로세스의 BornToEndure.Pet 최종 6/6 Success, errors=0, warnings=26. P01.Lifecycle(12), P02.ItemTransaction(7), P02.StatContract(1), P03.DamageLifecycle(3), P03.Element(1), P03.ProjectilePool(2). 괄호는 경고 수다. 리포트 Saved/Automation/P03/index.json, 로그 Saved/Logs/P03Automation.log. 첫 실행도 6/6 통과했으며 Water/Ice Arrow 실제 무기·명중 경로와 Water 보너스 검증을 확장한 뒤 재실행한 결과도 6/6 통과했다.
- **검증 내용** — Fire100→90/Water100→10/Normal·Poison·Bleed 및 빈 저항 재초기화, 비유한·과대/음수 저항, 준비 전 피해·이전 대상 세대·동일 공격 ID·HP 초과 피해·Pet/비Pet EXP/Gold, 실제 Bullet/Arrow 속성·보너스·명중 및 반환, 아군 명중 무시, 발사 후 Stat/무기/Pet 변경의 snapshot 유지, 이전 발사체 타이머 무효화, 공유 임대·반환 대기 중 요청 거부·같은 클래스 재등록·3초 수명 반환·마지막 탄의 풀 정리를 확인했다. 자동 명중은 OnProjectileHit 호출 검증이며 실제 이동 경로·물리 충돌·화면 이펙트 판정은 아래 수동 항목이다.
- **데이터** — MCP로 Fire/Water/Ice 무기 DA의 AttackElement와 두 Pet DA의 다섯 보너스 비율을 저장·재조회했다. FGameplayTag 쓰기는 태그 이름 문자열을 요구하여 최초 export-text 형식 요청은 거부됐고, 변경되지 않았음을 읽은 뒤 태그 이름으로 정상 저장했다. 다른 Pet 기본값은 유지했다. 기존 사용자 변경 6개 파일의 SHA-256 작업 전후 일치를 확인했다.
- **남은 확인** — 실제 로비→게임의 적 스폰/AI, 물리 명중·이펙트·HUD/입력·실제 전투 보상은 수동 결과 대기다. 이번 작업에서 별도 PIE·Blueprint compile은 실행하지 않았다. 테스트 등록 전의 기존 EnemyDataRow·ItemDataRow·WeaponItemDataRow 기본값 미지정 LogClass Error는 남아 있다. 경고는 의도한 실패 입력과 이펙트 미설정 native 적 fixture 및 P01/P02 회귀 경고를 포함한다. Editor는 정상 재실행하며 P03은 IN_PROGRESS, P04 이후는 NOT_STARTED로 유지한다.

#### P03 수동 테스트 — 한 세션, 세 묶음

로비에서 Pet을 선택하여 PetTest에 진입하고 기존 디버그 창·Object Pool 상태·Output Log를 연다. 로그는 `[P03]`로 필터링한다. 숫자 경계·이전 세대·중복·비Pet 처치는 자동 검증으로 맡기며, 아래에서는 실제 이동·충돌·화면·보상 흐름만 확인한다.

| 테스트 | 간단한 절차 | 원하는 결과 |
|---|---|---|
| 1. 무기별 실제 명중 | Fire → Water → Ice를 차례로 지급하고 적을 공격 | Bullet·Arrow가 적에 명중하고 적 HP·처치·명중 효과 정상. 로그 속성은 Fire/Water/Ice에 대응. 아군에게 피해 없음 |
| 2. 발사 중 교체·제거 | 탄이 날아가는 중 Fire → Water 교체. 마지막 Pet도 제거하고 풀 상태를 약 3초 후 확인 | 이미 발사된 탄은 명중 또는 수명 종료까지 유지. 사용자가 없는 풀은 마지막 탄 반환 후 제거. 다른 Pet이 사용 중인 풀은 유지 |
| 3. 기존 플레이·보상 | 다중 Pet으로 전투하고 상점 구매·레벨업 보상을 각각 한 번 이용 | 이동·추적·공격과 무기 변경 정상. 처치 EXP·Gold·Pet 통계 정상, 중복 지급이나 공격 정지·크래시 없음 |

`Test_1`의 현재 HP는 5이므로 공격 snapshot 피해가 33이어도 실제 적용과 통계는 남은 HP 5가 될 수 있다. 로그의 원본·저항후·적용·HP를 구분한다. 풀은 마지막 임대 해제 직후 활성 탄만 잠시 남아 있어도 정상이며, 현재 두 발사체의 설정 수명은 3초다.

결과는 `1 정상/증상, 2 정상/증상, 3 정상/증상`으로 충분하며 실패 항목만 `[P03]` 로그를 첨부한다. 수동 결과를 받기 전 P03은 IN_PROGRESS로 유지한다.

#### P03 사용자 로그·수동 결과와 완료 판정

2026-11-28 KST 사용자 첨부 `b0527f9f-2220-43d0-989d-69306fe39e07/붙여넣은 텍스트.txt` 1,544줄을 분석했다. 아래 로그 근거는 첨부 범위의 관측이며 전체 세션 로그·육안 이펙트 검증으로 확대하지 않는다.

| 항목 | 확인한 결과 | 근거·한계 |
|---|---|---|
| 준비·사망 | 전투 준비 81건과 사망 81건의 적 Actor·활성화 세대 집합 일치, 같은 세대 중복 사망 없음 | 각 사망의 마지막 HP=0, 피해 전 준비 상태 확인 |
| 피해·명중 | 피해 115건·양수 명중 115건, 공격 ID 중복과 명중/피해 값 불일치 없음 | 출력 소수점 반올림을 고려해 연속 HP 감소·저항 후 피해 이하 적용 확인 |
| Fire 저항 | 원본82.50→저항후74.25, 실제 적용은 남은 HP5.38 예시 확인 | Fire 피해 104건 중 53건은 0.9배, 51건은 저항 없는 1.0배 |
| Ice 명중 | 원본90→저항후90→적용90, 잔여HP17.50 예시 확인 | Ice 피해 11건; Arrow 실제 명중 경로 확인 |
| 공격 속성 범위 | 발사 snapshot Fire137·Ice12·Normal3건 | Water 수동 로그 없음. Normal3건은 명중/피해 로그가 없어 수동 피해 통과로 기록하지 않음. Water·Normal 수치 및 Water/Ice Arrow 경로는 앞선 자동 검증 결과 유지 |
| 발사 중 풀 해제 | Bullet 활성잔류3→2→1→0, 최종 풀유지=0 | 첨부544·545·550·551행. 마지막 로그에서도 Arrow·Bullet 활성잔류0·풀유지0 |
| 교체·Pet 제거 | 사용자 보고로 발사 중 교체와 Pet 제거 시 이상 없음 | 자동 snapshot·풀 검증과 함께 사용자 수동 결과 반영 |
| 기존 플레이 보상 | 사용자 보고로 기존 플레이 보상 문제없음 | EXP·Gold 지급 횟수나 HUD 값을 첨부 로그만으로 별도 계수하지 않음 |
| 오류 표시 | 첨부 내 Warning/Error/Fatal/ensure·실패·거부 표기 없음 | 필터링된 첨부 범위 결과이며 기존 전체 startup 오류가 해결됐다는 의미는 아님 |

기존 UHT·UE5.8.4 Editor 빌드·링크 및 최종 P01/P02/P03 Automation 6/6 Success(errors=0)에 위 실제 전투 로그와 사용자 교체·제거·보상 결과를 합산하여 P03을 COMPLETED로 판정한다. Water 수동 명중과 이펙트 육안 관측은 별도 확인 근거가 없음을 유지한다. 기존 구조체 초기값 미지정 LogClass Error와 후속 Phase 과제는 그대로 남기며 P04 이후는 NOT_STARTED다.

이번 반영은 결과·상태 문서만 수정했으며 코드·애셋 변경, 추가 빌드·Automation·Editor 조작·PIE 실행은 하지 않았다.

**위험·복구** — generic Damage의 직접 호출자와 BP 반응, 풀에 새 대상을 재등록하는 wave 순서를 확인한다. P03 스냅샷/DA/태그를 한 단위로 복구하고 기존 무기 2계열 재검증. **완료** — 수치, 재사용, 기존 보상·FX 및 실제 속성 데이터 readback 통과.

### P04 — Pet 피격·Downed

**목적·상태** — 필수, 선행 P03, COMPLETED. Pet의 현재 HP와 단일 Downed 전이를 도입한다.

| 파일 | 변경 및 이유 |
|---|---|
| PetStatTypes.h | Alive/Downed 열거형으로 생명 상태와 Actor 수명 분리 |
| PetBaseDataAsset.h | 속성별 저항 맵 추가. 저항 미설정 시 0 |
| PetStatComponent.h, PetStatComponent.cpp | 현재 HP 별도 보관, 초기값·피해·최대 HP 제한, 기존 스탯 조회와 호환 |
| PetCompanionCharacter.h, PetCompanionCharacter.cpp | 피해 출처·대상·HP 검증 및 Downed 단일 확정, HP/생명 상태 알림 |
| PetCompanionAIController.h, PetCompanionAIController.cpp | Downed 시 BT·경로 추종·Focus 정지 및 재시작 차단 |
| PetCombatComponent.cpp | Downed의 새 공격·타이머 시작 차단 |
| BaseEnemyCharacter.h, BaseEnemyCharacter.cpp | 실제 공격 직전 겹침 목록에서 최근접 유효 Player/Pet 선택 |
| PetHealthTests.cpp | 피격·Downed·기존 탄 유지·대상 변경·풀 반환 검증 |

**확정 정책** — ATK는 저항 적용 뒤의 피해이며 최종 피해는 ATK × 100 / (100 + max(0, DEF))다. Player/Pet 출처의 아군 피해를 차단하고 적·환경 피해를 받는다. HP 초기값은 DA 값 또는 최대 HP이며 최대 HP 감소 시 현재값만 제한한다. 최대 HP가 증가해도 자동 회복하지 않는다. 초기 HP 0은 Downed로 등록하며 AI를 실행하지 않는다.

Downed에 진입하면 생명 상태를 먼저 확정하고 AI·이동·공격을 중단한다. 명시적 제거 전까지 Actor·Manager 소유 목록·장비·아이템·시너지를 보존한다. P03 발사 시점 정보로 이미 발사한 탄의 명중·반환을 계속 처리한다. 부활, Status UI, Downed 애니메이션은 후속 범위다.

적은 첫 겹침 목록을 다음 타이머 틱에서 읽고 이후 기존 쿨다운마다 범위 안 유효 후보를 재평가한다. 동거리에서는 Actor 이름의 사전순으로 선택한다. Player 또는 Pet에 대한 BT 추적 정책은 현행 경로를 사용한다. DA/PetMap/Blueprint 패키지는 편집하지 않는다. 기능 검증에 집중하며 방어·피해 밸런스 조정은 범위 밖이다.

**구현 검증 (2026-11-30 KST)** — UE 5.8.4 Win64 Development Editor 빌드·링크 성공. UHT 생성 코드에 ElementResistances 반영 확인. BornToEndure.Pet 자동화 8/8 Success(테스트 오류 0, 경고 32). 신규 P04.Health 및 P04.EnemyNearestTarget 통과. 첫 컴파일의 StopForDowned 접근 지정 오류를 수정했고, DLL 점유는 미저장 패키지 0·PIE 종료 상태를 확인한 뒤 Editor 정상 종료로 해제했다. 첫 최근접 테스트의 동일 프레임 Tick 문제는 테스트의 프레임 증가로 수정 후 전체 재실행했다. 기존 시작 시 구조체 초기값 LogClass Error는 남아 있다. 이 자동 검증에는 실제 맵 PIE와 밸런스 검증이 포함되지 않았다.

**수동 검증 (한 세션)**

1. **적 대상 선택** — Pet과 Player를 적 공격 범위에 두고 거리 순서를 바꾼다. 다음 공격에서 더 가까운 유효 대상이 맞는지 확인한다.
2. **Downed와 발사 유지** — 공격 중인 Pet을 적에게 노출한다. Downed 전이 직후 이동·새 발사가 멈추고 목록·무기는 유지되는지, 이미 떠난 탄은 계속 명중하는지 확인한다. 현재 방어 수치에서 자연 전이가 오래 걸리면 수치 변경 없이 자동화 결과를 사용한다.
3. **회귀** — 플레이어 피격, 적 처치 EXP·Gold, 명시적 Pet 제거를 확인한다. Output Log는 [P04]로 필터링한다.

**사용자 수동 결과와 완료 판정 (2026-11-30 KST)**

| 항목 | 결과 |
|---|---|
| 적 추적과 타격 | 적이 Player를 계속 추적하는 것을 사용자 확인. P04는 기존 Player 추적과 범위 내 최근접 타격을 구분한다. Player/Pet 거리 역전 시 타격 전환은 자동 검증으로 확인했으며 별도 수동 관측은 미보고다. |
| HP·Downed | Pet HP 감소와 Downed 후 공격 중단을 사용자 확인. 다른 큰 이상은 보고되지 않았다. |
| Downed 전 발사체 | 수동 명중은 미확인. P04.Health에서 Downed 전 발사한 탄의 명중 피해 적용을 확인했다. |

기존 UE5.8.4 Editor 빌드·링크 및 자동화 8/8 통과와 위 사용자 수동 결과를 합산해 P04를 COMPLETED로 판정한다. 밸런스 확인은 이번 범위 밖이며 P05는 NOT_STARTED다. 이번 마무리는 문서 기록만 갱신했다.

### P05 — 상태이상

**목적·상태** — 필수, 선행 P04. 공용 DA를 참조한 공격이 수신자에 상태이상을 부착하며, 주기 피해와 이동 둔화를 한 정의에 함께 구성할 수 있다. 상태는 6절을 따른다.

| 파일 | 역할 |
|---|---|
| `CombatStatusEffectTypes.h`, `CombatStatusEffectDataAsset.h` | 태그·기간·중첩과 독립적인 주기 피해·이동 둔화 설정, 이름·설명 및 유효성 검사. 둘 다 비활성인 설정은 표식이다. |
| `PetWeaponItemDataAsset.h`, `BaseWeapon.h/.cpp` | 공용 DA 참조와 부착 확률을 저장하고 장착 시 유효한 설정을 값으로 복사. 동일 무기에서 같은 태그는 첫 유효 설정만 사용. |
| `CombatDamageEvent.h`, `PetCombatComponent.cpp` | `BuildAttackInfo`에서 효과 설정을 발사 스냅샷에 추가. 발사체는 기존 컨텍스트 전달 경로를 사용한다. |
| `BaseEnemyCharacter.h/.cpp`, `PetCompanionCharacter.h/.cpp` | `TakeDamage`에서 실제 양수 피해 및 콜백 후 대상 생존·활성 검증을 거쳐 적용. Enemy는 기본 이동 속도, Pet은 기존 Stat Source로 둔화를 계산. 풀 반환·Downed·EndPlay에서 효과를 정리한다. |
| `CombatStatusEffectComponent.h/.cpp` | 태그별 레코드와 대상당 타이머 하나. 만료, 틱, 스택, 세대 및 revision 검증. |
| `DefaultGameplayTags.ini`, `PetStatusEffectTests.cpp` | Burning·Wet·Frostbite·Poisoned·Bleeding·Plague 태그 및 임시 DA 기반 자동화. 실전 DA·DT와 BT는 편집하지 않는다. |

**데이터 계약** — 주기 피해는 고정량 또는 부착 시점 최대 HP 비율, 이동 감소는 고정 cm/s 또는 0~1 비율. 스택은 수치에 곱한다. 서로 다른 상태의 고정 감소는 합산하고, 비율은 배율로 합성한다. Pet 이동 수정은 기존 가산·배율·Override 우선 규칙을 따른다. 대상·태그당 레코드 하나를 유지한다. `Ignore`는 유지, `Refresh`는 기존 스택으로 기간 갱신, `AddUpToCap`은 상한까지 중첩하고 기간 갱신한다. 같은 태그에 다른 정의가 들어오면 활성 정의를 보존한다. 갱신 시 주기·사용 횟수는 유지하며 최근 성공 적용의 출처와 피해 값을 사용한다.

**시간·수명 계약** — 월드 시간 기준 가장 가까운 틱 또는 만료를 일회성 TimerManager로 예약한다. 동시에 도래하면 만료가 우선이다. 즉시 실행 설정은 명중의 피해 재진입 방지 구간이 끝난 뒤 다음 타이머 기회에 실행한다. 지연된 주기는 효과당 한 번과 콜백당 최대 8회만 실행하고 초과분은 건너뛴다. DoT는 틱마다 새 공격 ID를 사용하고 원래 출처를 유지하며 기존 저항·방어·보상 경로를 따른다. DoT에서 상태이상 재부착을 차단한다. 효과 처리 콜백 뒤 활성 세대와 레코드 revision을 검증해 풀 재사용이나 재부착 시 이전 실행을 폐기한다.

**복합 설정 예시** — Plague DA 한 개에 30초, 초당 최대 HP 1% 원시 피해, 이동 속도 10% 감소를 설정한다. 첫 실행을 1초 뒤로 두면 1~29초에 최대 29회, 즉시 실행을 켜면 정상 프레임에서 최대 30회다. 무기별 부착 확률은 DA 참조에 둔다. P07/P08에서 범위 대상 선정과 proc·스킬 실행을 연결할 때 같은 설정을 재사용할 수 있다.

**검증 및 완료 조건** — UE 5.8.4 Editor 빌드, Pet 자동화, 화상의 실제 전투 부착·갱신·주기 피해·만료 확인. 실제 맵의 다수 대상 동시·분산 적용 성능 검증은 승인에 따라 P11로 이관한다. 자동화에서는 공용 DA, 확률 0/1, 저항 100%, 스택, 즉시/만료 경계, 프레임 지연, DoT 처치·풀 재사용, Pet Downed·종료를 검증한다. 실제 PIE와 성능 확인 결과는 진행 기록에 명시한다.

### P06 — 가역 시너지와 단계

**목적·상태** — 현재 소유 인스턴스에서 안정적으로 tier를 선택하고 모든 Source를 회수한다. 필수, P02, 현재 COMPLETED.

**기존 → 목표** — 2절의 null LoadedData 경로와 제거 누락을 없앤다. Stat 행의 명시 태그는 한 인스턴스당 태그 하나씩 계산하며 복수 태그 가능. 기존 시너지 DA의 의미를 유지할 수 있도록 legacy 무기 포함 규칙을 정의한다. 신규 tier는 Stat 태그를 기본으로 한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Component/PetItemComponent.{h,cpp}` | `RebuildSynergyState`, `LoadSynergyDataAsync`, `OnSynergyDataLoaded`, `GetDominantElementTag`, `EndPlay`, `OnSynergyChanged` | LoadedData 집계 대체, 보유 snapshot·활성 집합 차이·안정 Source·로드 수명 관리 | 재적용과 철회 정확성 |
| MODIFY | `S/Component/PetCombatComponent.{h,cpp}` | `DiscardPreparedWeapon` | 배치 거부 시 준비 무기만 회수 | 기존 장착 무기와 풀 임대 보존 |
| ADD | `S/Tests/PetSynergyTests.cpp` | `FPetSynergyTest::RunTest` | 격리 월드의 단계·Source·로드 수명 및 무기 후보 회수 검증 | 실패와 재시도 회귀 검증 |
| MODIFY | `S/Data/PetSynergyDataAsset.h`, `S/Component/PetStatComponent.{h,cpp}` | 그룹·tier·priority·StatSource, 런타임 override 식별 구조 | 그룹 승강과 수정 슬롯 충돌 해결, batch | 결과 결정성 |
| MODIFY | `/Game/Data/Synergies/DA_Synergy_Test_Fire` | legacy 정책과 기존 조건 | 조건 ×1, Defense +999 유지. 무기 포함 여부 명시 | 기존 테스트 정의 복구 |
| REUSE | `/Game/Data/DataTableRow/DT_StatItem`, `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_01`, `Config/DefaultGame.ini` | 행 태그/PrimaryAssetId | DT RowName 유지·현행 스캔 사용 | 로딩과 에셋 계약 보존 |

**C++ 명세** — `UPetSynergyDataAsset`에 `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)` 형식의 `FGameplayTag SynergyGroup`(empty는 DA별 독립), `int32 TierThreshold=0`, `int32 Priority=0`, `bool bCountEquippedWeapon=false`. 시너지 그룹과 조건 태그는 동일할 필요가 없다. `RequiredTagCounts`의 모든 exact tag 조건 충족 후 그룹별 최대 tier. `TMap<FPrimaryAssetId, FGuid> ActiveSynergySources`(Pet별 private), `TSharedPtr<FStreamableHandle> SynergyLoadHandle` 및 reload revision, 이미 로드된 DA `UPROPERTY` 유지. `bool RebuildSynergyState(...)`, `TMap<FGameplayTag,int32> BuildSynergyTagCounts(TConstArrayView<FPetItemInstance>, const FPetItemInstance*, bool) const`. 제거→추가→해당 Stat batch→기존 `OnSynergyChanged(DA,bool)`를 안정 순서로 방송. 동일 활성 set이면 새 Source 발급 없음. 데이터 준비 뒤 현재 소유 snapshot을 다시 읽는다. 현재 Legacy `GetDominantElementTag`의 호출/BP 사용이 있으면 결정적 비교로 뷰만 제공. 신규 전투 속성의 입력은 무기 DA(P03 이후)에서 온다.

구성 뷰는 P07의 무기/공격 속성·trait과 P08의 skill 변형을 추가할 수 있는 그룹/priority resolver와 활성 목록을 제공한다. 기존 `RequiredTagCounts` 값이 0 이하인 정의나 동일 ID 중복은 로딩 진단과 미적용. 초기 Combat 기능 없이 P02 완료 직후 독립 검증 가능. 추가 모듈 없음.

**에디터 명세** — 기존 Fire test DA를 읽고 ×1 조건과 +999 유지. 권장 legacy 호환은 해당 DA가 명시적으로 무기 FireSet을 포함하도록 설정하고 신규 tier에는 false. 시작 무기가 있는 Pet에서도 비활성을 검증하려면 fixture에서 무기를 제거하거나 비Fire 무기를 장착한다. Fire 5/10 및 Poison 5의 스킬 자산 구성은 P08.

**절차** — ① Stat 인스턴스 태그 및 무기 opt-in으로 집계한다. ② 비동기 완료와 인벤토리 변경을 한 평가 경로로 연결한다. ③ 그룹·동률·diff 순서와 GUID 회수를 작성한다. ④ 변경 전후 modifier/cache/이벤트를 비교한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 해제·재적용 | Editor Build + 자동화 또는 PIE, FireSet 1 및 Defense D | 활성→아이템 제거→재추가×3, 같은 입력 재평가 | D+999→D→D+999, 중복 Source 0. 조건 불충족 후 잔여 +999·이벤트 중복은 실패. |
| 티어·충돌 | 자동화, 5/10 동일 그룹과 우선순위 fixture | 4→5→10→9→4, 다중 태그, 입력 순서 섞음 | 비활성→5→10→5→비활성. 다른 그룹 합성, 동일 슬롯의 후보 계산 결과 결정적. |
| 로딩/교체 | PIE, 로딩 전 지급·해제, 태그 무기 교체, 2 Pet | 늦은 완료, 오래된 callback 및 Pet 삭제, 동시 초기화 | 최종 인벤토리 기준 평가. 다른 Pet의 데이터/Source 유지. |

**위험·복구** — 기존 +999는 테스트 수치로 밸런스를 크게 바꿀 수 있어 전투 비교에 명시한다. 단계 변경만 복구하고 P02 Grant를 다시 검사한다. **완료** — 정확 집계·티어·Source 회수·로딩·시너지 UI 조회 계약이 검증됨.

#### P06 승인 범위와 진단 로그

- PetItem은 보유 예정 태그와 승인된 정의로 단계 차이를 계산한다. PetStat은 이 차이와 아이템 수정자를 한 배치로 적용한다. 보유 목록·장착 상태·활성 목록 확정 뒤 Stat과 시너지 변경을 통지한다. 단계 전환은 최종 최대 HP에만 현재 HP를 맞춘다.
- 같은 그룹은 조건을 충족한 최고 단계 하나를 적용한다. 동률은 Priority 내림차순, PrimaryAssetId 오름차순이다. 그룹 간 가산·곱산 스탯은 합성한다. 시너지 Override 후보는 Priority와 PrimaryAssetId로 결정하며, 동일 스탯의 아이템 Override보다 우선한다.
- 승인된 보완 범위는 준비 무기 회수용 PetCombatComponent의 DiscardPreparedWeapon, 격리 월드 자동화 PetSynergyTests.cpp다. Pet별 로드 핸들과 Source는 EndPlay에서 회수한다. Downed 상태에서 활성 시너지를 보존한다.
- `[P06]` 검색으로 로드·평가·단계 전환·Source·종료 로그를 확인한다. `-LogCmds="LogPetSynergy Verbose,LogPetStatSynergy Verbose"`는 태그별 수량, 후보 판정, 최종 스탯 전후 값까지 출력한다.
- 변경 전 Editor 조회에서 Fire DA 조건은 `Combat.Element.Fire ×1`, 보너스는 가산 Defense +999였다. Fire 무기와 `Stat_Fire_01`의 공통 시너지 태그는 `Item.Synergy.FireSet`이다. 이후 별도 승인된 테스트 에셋 구성에서 진단용 DA는 보존하고 일반 스탯 아이템의 해당 조건 태그 네 건을 교체했다.

#### P06 테스트용 시너지 에셋 및 아이템 조합

`/Game/Data/Synergies`의 신규 7개 DA는 테스트 수치다. 각 계열은 필요한 태그 수에 맞춰 2단계 또는 4단계를 활성화한다. 온도차는 독립 정의이며 두 조건을 함께 만족할 때 다른 계열과 합성된다. `FireSet`, `IceSet`, `WindSet`는 기존 `Item.Synergy.*` 태그다. 공통 `Priority=0`, `bCountEquippedWeapon=false`로 저장했다.

| DA | 표시 이름 | 조건 | 보너스 |
|---|---|---|---|
| `DA_Synergy_P06_Fire_02` | 화력 집중 I | FireSet ×2 | 공격력 +8% |
| `DA_Synergy_P06_Fire_04` | 화력 집중 II | FireSet ×4 | 공격력 +15%, 치명타 확률 +3%p |
| `DA_Synergy_P06_Ice_02` | 서리 방벽 I | IceSet ×2 | 최대 HP +10% |
| `DA_Synergy_P06_Ice_04` | 서리 방벽 II | IceSet ×4 | 최대 HP +18%, 방어력 +10% |
| `DA_Synergy_P06_Wind_02` | 순풍 I | WindSet ×2 | 이동 속도 +6%, 공격 속도 +5% |
| `DA_Synergy_P06_Wind_04` | 순풍 II | WindSet ×4 | 이동 속도 +10%, 공격 속도 +10% |
| `DA_Synergy_P06_FireIce_02` | 온도차 | FireSet ×2 및 IceSet ×2 | 치명타 확률 +4%p, 치명타 피해 배율 +0.15 |

| DT_StatItem 행 | 시너지 계열 태그 |
|---|---|
| `Stat_Attack_01` | FireSet |
| `Stat_Attack_02` | FireSet · WindSet |
| `Stat_Health_01` | IceSet |
| `Stat_Defense_01` | IceSet |
| `Stat_Crit_01` | FireSet · WindSet |
| `Stat_AttackSpeed_01` | FireSet · WindSet |
| `Stat_MoveSpeed_01` | WindSet |
| `Stat_Range_01` | IceSet · WindSet |
| `Stat_Luck_01` | WindSet |
| `Stat_Fire_01` | FireSet |
| `Stat_Ice_01` | IceSet |
| `Stat_Wind_01` | WindSet |
| `Stat_Poison_01` | WindSet |
| `Stat_Bleed_01` | FireSet |
| `Stat_Berserk_01` | FireSet · WindSet |
| `Stat_GlassCannon_01` | FireSet |

`DT_StatItem`의 12개 `SynergyTags` 셀을 변경했다. 기존 Fire 진단 DA의 `Combat.Element.Fire ×1`·방어력 +999 조건은 유지했다. 현재 스탯 행에서 진단 발동 조건인 `Combat.Element.Fire` 네 건을 교체하여 신규 시너지 결과가 방어력 +999의 영향을 받지 않게 했다. 16개 행의 ID·가격·스탯 수정자 및 나머지 필드는 전후 비교에서 일치했다.

UE-MCP로 두 변경의 dry run, 8개 패키지 지정 저장, DA 속성·DT 16행·`PetSynergy` 등록 ID 8개를 확인했다. 저장값 계산에서 각 계열의 1→2→4→3→1은 비활성→2단계→4단계→2단계→비활성으로 일치했다. Fire 2와 Ice 1→2→1 조합은 화력 집중 I 단독→화력 집중 I·서리 방벽 I·온도차 동시 활성→화력 집중 I 단독으로 일치했다. 이 계산은 저장 데이터 검증이다.

`PetTest` PIE에서 서로 다른 두 Pet이 정의 8개를 각각 로드·검증했고 시작 무기만으로는 활성 시너지가 없었다. 정상 종료와 두 Pet의 종료 정리 로그를 확인했다. `GiveItemToPet`의 `FItemDataHandle` 필드가 리플렉션에 노출되지 않아 UE-MCP 직접 지급이 거부됐고, 현재 레벨업 보상은 무기만 지급한다. UE-MCP에서 실제 스탯 아이템 지급을 통한 단계 승강·조합 효과 관측은 미실행이다. UE-MCP에서 기존 `BornToEndure.Pet.P06.Synergy` 격리 자동화 1/1 통과, 오류 0을 확인했다. 해당 자동화는 별도 메모리 테스트 데이터로 단계·Source·두 Pet 격리를 검사한다. 이후 사용자 수동 테스트에서 시너지 적용과 추가·제거에 따른 스탯 변화가 정상임을 확인했다. 개별 단계와 교차 조합별 수치는 별도 보고되지 않았다. 기존 자동화·저장값 검증과 합산하여 P06을 `COMPLETED`로 전환한다.

### P07 — 공격 방식과 무기 효과 통합

**목적·상태** — P07은 진행 중이며 다음 구현은 M02 운영 무기 상태이상 이전이다. M01-A~C에서 공통 피격 결과, 공격·발사체·명중 식별자, 효과 판정·예산, 비동기 준비와 실제 공격 스냅샷을 연결했다. M00 기준선과 M01 통합 인수의 남은 항목은 §18, 실행별 증거는 §11에 기록한다. M00~M04는 P07 내부 단계이고 E 액티브 스킬 연결은 P08에서 별도 승인한다.

> 기준: 2026-11-30 KST · Unreal Engine 5.8.4 · C++ 중심 · GAS 미사용
>
> 분석 기준: `toproof25/BornToEndure`, `feat/pet-system` 브랜치 및 `Docs/Plans/PetSystemRework.md`
>
> 문서 상태: v5 설계 기준선 · 2026-12-01 KST M01-C까지 진행 반영
>
> 원본: `BornToEndure_WeaponEffectArchitecture_P07_P08.md`의 설계·기존 소스 분석 기록을 보존하고 필수 개선안과 최종 사용자 결정을 통합했다.
>
> 아래 설계 예시와 권장값은 구현 목표를 담는다. 현재 구현과 실행 결과는 §18 체크리스트 및 §11의 RunId를 기준으로 확인한다.
>
> 표기: **[확정]** 사용자 요구로 결정된 규칙 · **[권장 기본안]** 구현 초기값 · **[확인 필요]** 현행 소스/애셋과 대조 후 확정할 규칙.

#### 0. 설계 결정 요약

1. **공격 방식(Delivery)과 무기 효과(Effect)를 분리한다.** `ABaseWeapon` 자식은 *어떻게 적중하는가*를 담당하고, 효과 정의는 *언제·누구에게·무엇을 할 것인가*를 담당한다. 현재 `ABaseWeapon::OnAttack(FPetAttackInfo, TargetLocation)` 계약을 유지할 수 있다. **`ABaseWeapon::Attack()`이라는 유일한 신규 진입점을 강제하지 않는다.** 향후 별도 리팩터링에서 결정한다.
2. `OnDamageStatusEffects`는 **무기 DA의 `OnHitEffects`에 등록되는 `ApplyStatus` 효과**로 흡수한다. 기존 `UCombatStatusEffectDataAsset`과 `UCombatStatusEffectComponent`는 보존한다.
3. **무기 공격과 파생 공격은 `FWeaponEffectBinding` 및 `UWeaponEffectDataAsset`이라는 동일한 효과 데이터 타입을 사용한다.** 모든 유효 적중은 **현재 공격의 `OnHitEffects`만** 검사한다. `Root/Child`에 따른 목록 선택 분기와 별도 `ChildOnHitEffects` 타입·필드를 만들지 않는다.
4. 각 효과 DA도 동일한 이름과 타입의 `OnHitEffects`를 선택적으로 소유한다. 폭발·장판·연쇄·낙뢰처럼 효과가 **새로운 적중을 만들어낼 때**, 그 효과 DA의 목록을 새 공격 컨텍스트에 설정한다. 예: `A무기 → 폭발 → 화상 → 종료`. 화상이 새 적중을 생성하지 않으면 그대로 종료하고, 최초 무기 목록을 자동 상속하지 않는다.
5. 장착/시너지/피해 전 효과(E/H)는 적중 효과와 **동일한 효과 정의 타입**을 재사용하되 `EventEffects`에서 해당 이벤트로 실행한다. `OnHitEffects`에 섞거나 파생 공격에 상속하지 않는다.
6. 순간 효과는 공통 실행기에 데이터로 처리한다. 지속 공간을 차지하는 장판·회복 구슬만 Actor로 만든다. 상태이상·대상별 구름 누적은 컴포넌트에 둔다.
7. 기존 Pet의 `Stat`/`Item`/`Combat`, `EffectSubsystem`, `ObjectPoolSubsystem`, 공격 컨텍스트의 세대 검사 및 보상 구조를 활용한다. 신규 범용 시스템을 한 번에 전면 도입하지 않는다.
8. 구현은 범용 재귀 그래프 엔진이 아니라 **적중 결과가 가리키는 현재 공격의 효과 목록을 실행하는 작은 공통 실행기**로 시작한다. 효과 DA 간 순환 참조는 에셋 검증 시 거부하고, 런타임에는 예외 상황을 위한 최소 실행량 상한만 둔다.
9. **피격 대상은 공격 정보로 자신의 피해·회복·상태 수신 결과를 계산한다.** 하지만 적 Actor가 무기별 적중 효과 목록을 직접 해석하지는 않는다. **공통 적중 처리 계층**이 피격 결과 확정 후 현재 공격의 `OnHitEffects`를 검사하고 효과를 실행한다. 이것이 최초·파생 공격 모두의 단일 전투 파이프라인이다.
10. **Actor 생성은 공격의 물리적 존재·월드 지속성에 따라 결정한다.** 폭발은 순간 범위 검사·피해·Niagara/Sound로 처리하며 폭발 Actor를 만들지 않는다. 화염장판은 30초 동안 위치·주기 피해·수명을 가져야 하므로 `AActor`로 생성한다. 효과 DA와 공격 정보의 타입은 Actor 사용 여부와 무관하다.
11. **[확정] 개선안 6은 이번 개정에서 제외한다.** AoE 효과의 무기 방식별 호환성 제한, `AllowedWeaponTypes`/`AllowedDeliveryTypes`, 중복 발동 강제 제한은 추가하지 않는다. 해당 위험은 콘텐츠 설계에서 통제하고 추후 독립적으로 검토한다. 단, 일반 런타임 폭증을 차단하는 안전 예산은 유지한다.
12. **[확정] 장판은 개수 상한 내에서 독립적으로 작동한다.** 장판 간 피해/화상 시도는 병합하거나 서로 상쇄하지 않는다. 생성 즉시 피해는 없으며 **t=1초에 첫 피해**, t=1,2,...,30초에 총 30회 처리한 뒤 종료한다.
13. **[확정] 장판의 상태이상 확률은 장판·틱·대상마다 매번 새로 추첨한다.** 이미 화상 상태여도 건너뛰지 않는다. 성공하면 기존 단일 화상 상태의 **만료 시각을 `Now+Duration`으로 갱신**하고, DoT 피해 주기/다음 피해 시각은 유지한다. 동일 대상·동일 상태의 독립 화상 인스턴스를 무제한 생성하지 않는다.
14. **[필수] 검증 가능한 전체 소프트 참조 그래프를 장착 준비 시점에 해소·비동기 로드하고 활성 공격이 종료될 때까지 Lease로 유지한다.** `PerAttack` 추첨 상태는 불변 Spec/DA가 아니라 공격 루트가 공유하는 런타임 상태에 둔다. 효과 바인딩은 실행 시 **한 계층에서만 1회 확률 판정**한다.
15. **[필수] 피해 파이프라인과 런타임 예산을 고정한다.** 피해 순서는 기본 공격 수치→공격자 속성/치명타→`BeforeDamage`(H)→피격자 방어·저항→보호막·HP→확정 결과→적중 후 효과다. 즉시 파생 안전 예산과 30초 장판 반복 예산은 서로 분리한다.

---

#### 1. 소스에서 확인한 현재 상태와 제약

| 확인 대상 | 확인된 사실 | 설계 영향 |
|---|---|---|
| `Docs/Plans/PetSystemRework.md` | P01~P06 완료 기록, **P07 무기 특수 효과·P08 액티브 스킬 미착수** | 현재 P07은 실제로 설계할 대상, E의 스킬 교체는 P08에 걸친다 |
| `UPetWeaponItemDataAsset` | `AttackElement`, `TArray<FWeaponStatusApplication> OnDamageStatusEffects`, `WeaponClass`, `WeaponStaticMesh`, `WeaponPrimaryAssetIds` | DA의 **신규 `OnHitEffects`**는 공격 시 스냅샷에 복사되고, `EventEffects`는 장착/시너지/피해 전 이벤트를 담당. 현행 필드는 마이그레이션 중 유지 |
| `ABaseWeapon` | `OnAttack(FPetAttackInfo, TargetLocation)`, `GetOnDamageStatusEffects()` 및 장착 시 효과 값 복사 | `OnAttack`은 공격 방식 선택만 맡기고, 효과는 공통 컨텍스트로 분리 |
| `AFireWeapon`, `UPetFireWeaponItemDataAsset` | 풀에서 `ABaseProjectile` 요청. `ProjectileClass`, `FProjectileData`(Count/Speed/Size) 사용. 현재 `AFireWeapon::OnAttack`은 **한 번에 Actor 1개 요청** | 멀티샷 Count 처리와 충돌당/공격당 확률 기준을 별도 정해야 함 |
| `UPetCombatComponent` | `BuildAttackInfo()`에서 공격마다 `FGuid AttackId`, Pet ID, 단일 공격 속성, 상태이상 스냅샷, 크리티컬·속성 보너스 계산 | 공격 실행 당시 능력치를 고정하는 정책 유지. **현재 공격의 `OnHitEffects`** 스냅샷 추가 |
| `ABaseProjectile` | 공격 정보 보관 → 충돌 → 적의 `TakeDamage(FCombatDamageEvent)` 호출 → 풀 반환. 세대 검사/타이머 정리 존재 | 적중 이벤트는 발사체에서 공통 실행기에 전달. 무기 Actor 수명과 독립이어야 함 |
| `ABaseEnemyCharacter` | 속성 저항과 HP를 계산, 실제 피해량을 반환, 사망 시 보상 방송 후 풀 반환. 같은 활성화 세대에서 `AttackId` 중복 차단 | 처형·범위 피해도 기존 피해 기여/보상 계약을 통과해야 함. `AttackId`를 목적별로 구분 |
| `UCombatStatusEffectComponent` | 대상별 태그를 키로 지속 시간/중첩/주기 피해/이동 감소를 관리. `TryApplyStatus()`에서 확률을 추첨. DoT 재부착 차단 | 상태이상 로직 중복 개발 금지. *적중 후 적용 명령*만 범용 효과 실행기로 이동 |
| `UPetItemComponent` | 단일 무기 슬롯·아이템 변경, 시너지 태그 수량·그룹별 승자, `FGuid SourceId`로 스탯 수정자 회수, `OnSynergyChanged` | E의 상시 강화와 조건부 스킬 교체는 아이템/시너지 변경 시 재평가 |
| `UPetSynergyDataAsset` | `RequiredTagCounts`, `SynergyGroup`, `TierThreshold`, `Priority`, `bCountEquippedWeapon`, `StatBonuses` | Fire 5 조건의 선행 기반은 이미 있다. 아직 스킬 override 필드는 없음 |
| `UPetBaseDataAsset` | 기본 스탯·저항·시작 무기 등 있음. **Pet 고정 특화 속성 필드는 확인되지 않음** | E의 `SpecialtyElement`를 새로 정의. 현재 `GetDominantElementTag()`와 혼동 금지 |
| `UEffectSubsystem` | `FPrimaryAssetId` 기반 preload/unload, 위치 기반 Sound/Niagara 재생 | 지속·부착 FX, 종료 FX가 필요한 B/G에 맞춰 출력 계약 확장 |
| 현행 공격 대상 검사 | `UPetCombatComponent::IsValidAttackTarget`은 `ABaseEnemyCharacter` 중심. Pet은 아군 피해를 거부 | 회복/버프/아군 대상 무기는 *공격 방식*이 아니라 대상 정책·수신 능력도 확장해야 함 |
| 속성 | `Combat.Element.Lightning/Wind` 태그는 존재하지만 현재 피해 계산기 일부는 해당 속성을 Normal로 취급 | G의 낙뢰 피해는 초기 Normal로 명시하거나 Lightning 처리를 P07에서 별도 확장 |

##### 기존 상태이상 경로

`Weapon DA.OnDamageStatusEffects` → `ABaseWeapon::InitializeWeapon`에서 `FCombatStatusApplication` 값 복사 → `UPetCombatComponent::BuildAttackInfo` → `FPetAttackInfo.DamageContext.StatusEffects` → `ABaseProjectile::OnProjectileHit` → `ABaseEnemyCharacter::TakeDamage` → 실제 피해가 양수이고 대상이 살아 있을 때 `UCombatStatusEffectComponent::TryApplyStatus`.

**핵심 관찰:** 현행 `OnDamageStatusEffects`는 실제로 무조건적인 `OnHit`이 아니라 **피해가 적용된 후 살아 있는 대상에게만** 적용되는 특수 경로다. 마이그레이션할 때 이 기존 동작을 회귀 테스트해야 한다.

**이전 분석의 검증 범위** — 기준선 작성 당시 C++ 코드·계획 문서·에셋 파일 존재를 확인한 기록이다. `.uasset` 내부 수치 전체를 편집기에서 다시 조회하거나 이번 설계에서 새 빌드·PIE를 실행하지는 않았다. 아래 A~H는 사용자 요구를 신규 콘텐츠 설계로 정리한 것이다.

---

#### 2. 명확한 개념 및 책임 분리

##### 2.1 공격 방식: `ABaseWeapon` 자식

| 공격 방식 | 권장 런타임 클래스 | 적중을 확정하는 위치 | 효과 연동 |
|---|---|---|---|
| 단발 직선 발사체 | 기존 `AFireWeapon` | `ABaseProjectile` 충돌 | `OnDamageApplied` 후 공통 실행기로 사건 전달 |
| 포물선 발사체·대포 | 신규 `AArcWeapon` 또는 `AFireWeapon` 파생형 | 포물선 발사체 충돌·폭발 범위 판정 | 같은 공통 이벤트. 별도 중력/탄도 값은 무기 방식 DA에 |
| 근접 스윙 | 신규 `AMeleeWeapon` | AnimNotify 시점의 Sweep/Overlap 결과 정리 | 한 번의 스윙이 N명을 맞혔을 때 **대상별/공격별 확률 정책** 적용 |
| 레이저·빔 | 신규 `ABeamWeapon` | LineTrace 또는 지속 빔 갱신 | 최초 적중/주기 적중을 분리. 프레임마다 proc 추첨 금지 |
| 아군 대상 지원탄 | 기존 발사체 무기 재사용 가능 | 지원 대상 충돌 | 적의 `TakeDamage`가 아니라 회복/버프 수신 인터페이스로 전달 |

`AFireWeapon`이라는 이름의 **Fire는 발사(Fire)** 기능이지 화염 속성을 뜻하지 않는다. 당장 클래스/애셋을 대규모로 바꿀 필요는 없다. 나중에 혼동이 문제가 되면 호환성 검증 후 `AProjectileWeapon` 같은 명칭을 도입한다. `EWeaponType::Fire/Melee/Beam`은 공격 방식 분류이며, 속성 태그 `Combat.Element.Fire`와 독립이다.

**이번 마이그레이션의 확정 계약:** Pet AI/Combat는 **장착된 `ABaseWeapon` 참조를 통해 공격을 요청**하고, 실제 공격 방식은 `AFireWeapon`·`AMeleeWeapon`·`AArcWeapon`·`ABeamWeapon` 등 자식 클래스가 처리한다. 현행 `OnAttack(FPetAttackInfo, TargetLocation)`과 `UPetCombatComponent::BuildAttackInfo()`의 호출 관계를 유지해도 된다. 공격 스냅샷을 언제 만들고 어디에 전달하는지만 공통으로 보장한다. `ABaseWeapon::Attack()` 단일 비가상 진입점이나 `PerformAttack()` 템플릿 메서드 도입은 **비필수·향후 선택 사항**으로 남긴다. 명중 시 효과별 `switch`문을 자식 무기 클래스마다 중복해서 작성하지 않는다.

**경계 조건:** 공격 방식 클래스는 발사체·Trace·Sweep 등으로 **유효 적중 후보**를 만든다. 대상의 HP 계산·실제 피격 결과 확정·적중 효과 발동은 공격 방식 클래스가 아닌 공통 처리 계층이 담당한다. 따라서 같은 무기 효과 DA를 발사체·근접·포물선 등에 재사용할 수 있다. **이번 개정에서는 `DeliveryType`/`AllowedWeaponTypes`에 의한 효과 호환성 제한을 만들지 않는다.** A 폭발은 콘텐츠 기획상 단일 대상 발사체에만 부여한다. 추후 새로운 무기 방식에 잘못 연결할 위험은 승인된 콘텐츠 제작 규칙으로 관리한다.

##### 2.2 무기 효과: 데이터 기반 조합

| 역할 | 책임 | 상태 보관 여부 |
|---|---|---|
| `UWeaponEffectDataAsset` (신규 추상 데이터) | 효과의 고유 ID·설명·기본 인자·필요 애셋 | **읽기 전용 정의**. 실행 횟수/스택을 넣지 않음 |
| `OnHitEffects` (무기 DA와 효과 DA 모두 소유) | **동일한 `TArray<FWeaponEffectBinding>` 타입**. 무기의 목록은 기본 공격에, 효과 DA의 목록은 그 효과가 생성한 **새 공격**에 설정 | 읽기 전용 정의. 별도 하위 효과 타입 없음 |
| 효과별 파생 DA 또는 명확한 Typed Spec | 상태 부여·폭발·장판·처형·연쇄·회복 구슬·구름·피해 증감·스킬 변경 등의 타입 전용 설정 | 읽기 전용 |
| `FWeaponEffectBinding` (모든 목록의 공통 항목) | 언제·몇 %·몇 번·어떤 조건·어떤 DA가 실행되는지. **Root/Child 공통 구조체** | 읽기 전용 |
| 공격용 `FWeaponEffectBinding` 값 스냅샷 | 장착 시 검증한 정의를 동일 타입으로 복사하고 **공격 생성 시 확정한 수치**를 기록 | *해당 공격용 값*, 불변. 별도 Root/Child 효과 구조체 없음 |
| `FCombatAttackSpec` (새 공격 컨텍스트) | 이번 공격의 피해/출처와 **오직 이번 공격에 속한 `OnHitEffects`** 스냅샷 보유. 무기 발사체·폭발·장판 틱·연쇄 모두 동일 구조 | 공격/전달체 수명 동안 유지 |
| `FCombatHitResolver` (신규 권장 공통 처리 계층) | 전달 방식이 만든 `FCombatHitRequest`와 공격 스펙을 받아 수신자 적격성·피해 전 수정·피격 처리·확정 결과·후속 효과 실행까지 **순서 보장** | 초기 구현은 가벼운 C++ 서비스/함수로 충분. 별도 Actor/Subsystem 강제 아님 |
| `UWeaponEffectExecutor` (새 공통 C++ 실행 계층) | **`FCombatHitResult` 확정 뒤 현재 공격의 `OnHitEffects`만** 검증·실행. 효과가 새 타격을 만들면 효과 DA의 `OnHitEffects`로 새 `FCombatAttackSpec` 구성 | 가급적 무상태. Root별 최소 안전 예산만 런타임 기록 |
| 피해·회복 수신자(적/아군) | 받은 공격 스펙의 공격력·속성·대상 정책 등을 사용하여 **실제 HP·저항·회복 결과를 결정**. 무기별 적중 효과 정의를 순회하지 않음 | HP·상태·세대·사망 여부는 수신자 소유 |
| Pet 측 효과 런타임(기존 `UPetItemComponent` + 소규모 관리 클래스) | 장착 중 패시브 `SourceId`, 무기별 재발동 쿨타임, 시너지 반응, 스킬 override | **Pet 인스턴스별 상태** |
| `UCombatStatusEffectComponent` | 대상의 화상·중독·젖음·동상 등 지속 상태 관리 | **대상 인스턴스별 상태** |
| 전용 월드 Actor | 화염장판, 회복 구슬처럼 월드 위치·충돌·수명이 실제 게임플레이에 영향을 주는 것 | **Actor 인스턴스별 상태** |

효과 **유형마다 C++ 실행 로직은 필요**하다. 모든 효과마다 무기 Actor 자식 클래스를 만드는 것은 필요 없다. 예를 들어 B와 F는 서로 다른 `UWeaponEffectDataAsset`과 실행 Action을 조합하고, 실제 세계에 남는 장판/구슬에서만 별도 Actor를 생성한다.

**설계 제약:** 콘텐츠 제작자는 효과가 만들어내는 후속 공격의 경로가 결국 종료되도록 구성한다. `OnHitEffects`가 비어 있거나, 효과가 **새로운 적중을 생성하지 않으면 종료**한다. 상태이상 부여·스탯 변경·회복과 같은 효과는 처음에는 **Terminal(말단) 효과**로 취급한다. 여러 효과 DA에서 같은 말단 DA를 재사용할 수 있지만, DA 참조가 자기 자신으로 되돌아오는 순환은 허용하지 않는다. 범용 Effect Graph, 노드 에디터, 복잡한 재귀 상태 머신은 구현 범위에서 제외한다.

##### 2.3 발동 시점은 적중 하나로 통일하지 않는다

| Trigger | 정확한 정의 | 주요 예 |
|---|---|---|
| `OnEquip` | 장착 확정 후 패시브 1회 등록 | E의 Fire 피해 보너스 |
| `OnUnequip` | SourceId별 패시브 회수·재평가 | E 장착 해제 |
| `OnAttackCommitted` | 사격/스윙 실행이 성공적으로 시작된 시점 | 향후 추가 발사체, 공격 시 이펙트 |
| `BeforeDamage` | 공격 대상과 기초 피해가 확정됐고 HP 반영 전 | H의 대상 분류 피해 배율 |
| `OnHitConfirmed` | 충돌/스윕으로 유효 대상에 접촉했으나 실피해가 0일 수도 있음 | 무피해 접촉형 기믹용 |
| `OnDamageApplied` | **실제 HP 감소량이 양수로 확정** | 현재 상태이상 호환, A/B/C/D/F/G |
| `OnKill` | 대상 수명이 종료되고 사망 확정 결과를 받은 시점 | 향후 처치 시 폭발/보상 |
| `OnSynergyChanged` | 보유 태그·단계의 활성 상태가 바뀐 시점 | E의 스킬 교체·복구 |

**시점 순서:** `BeforeDamage` → 주 피해 적용 및 결과 생성 → `OnDamageApplied` → `OnKill`(사망한 경우). `OnEquip`과 `OnSynergyChanged`는 이 공격 루프 밖에서 실행한다.

**적중 시 데이터 선택은 단 하나:** 최초 무기 적중이든 폭발로 발생한 적중이든 `HandleResolvedHit(HitResult, AttackSpec)`의 **`AttackSpec.OnHitEffects`만** 평가한다. 최초 공격을 만들 때는 `WeaponDA.OnHitEffects`를 설정하고, 폭발 공격을 만들 때는 `ExplosionEffectDA.OnHitEffects`를 설정한다. **이것은 서로 다른 타입·실행 경로가 아니라 같은 구조체의 다른 데이터 인스턴스**다. `RootAttackId`·`Origin`은 통계·중복·디버깅 정책용 메타데이터이며 어떤 효과 배열을 읽을지 결정하는 스위치가 아니다.

##### 2.4 이 마이그레이션의 목적·비목표·절대 규칙

**목적**

1. Pet이 공격 방식별 구체 클래스, 폭발/장판 효과, 적 종류에 따른 피해 처리 방법을 알지 않아도 되게 한다.
2. 발사체·근접·빔·폭발·장판 틱 **어떤 공격도 공통 공격 정보와 공통 피격 처리 경로**를 거치게 한다.
3. 상태이상을 포함한 무기 적중 효과를 **같은 DA 참조/Binding 목록**으로 구성한다. 파생 공격은 자신의 효과 목록만 갖고 필요한 만큼 진행한 뒤 종료한다.
4. 피해 계산·사망/보상/풀 세대·FX·월드 Actor 수명을 분리하여 기존 시스템의 정상 동작을 보존한다.

**비목표(이번 단계에서 강제하지 않음)**

- `ABaseWeapon::Attack()` 하나로 모든 기존 호출을 바꾸는 대규모 API 변경, `OnAttack()` 함수명 변경, 현재 Pet AI 호출부 전면 개편.
- GAS, 범용 Ability Graph, Effect별 전용 무기 Actor 계층, 모든 효과의 Actor화, 모든 공격을 별도 Actor로 Spawn하는 구조.
- 모든 접촉에서 피해 또는 적중 효과가 반드시 발동한다는 규칙. 적중 효과의 `Trigger`와 대상 적격성에 따라 달라진다.

**절대 규칙**

- 모든 **실행 중인 공격/파생 공격**은 출처·공격 ID·대상 정책·피해/회복 정보·`OnHitEffects`를 담을 수 있는 **공통 공격 스펙**을 가진다. 적중 효과가 없으면 해당 배열은 빈 배열이다. 수명 긴 공격은 그 스펙을 안전하게 보관한다.
- 피격 대상은 **공격 정보에 기초한 피해·회복 결과**를 확정한다. **무기/효과 DA의 재귀 탐색·확률 검사·새 폭발 생성 책임은 피격 대상에 두지 않는다.**
- 피격 결과 확정 후 **공통 Resolver → Executor**가 `AttackSpec.OnHitEffects`를 평가한다. `OnHitConfirmed`는 유효 접촉, `OnDamageApplied`는 양수 실제 피해 등 개별 발동 조건을 만족해야 한다.
- `BeforeDamage`(H)는 피해 **이전**, `OnEquip`/`OnSynergyChanged`(E)는 공격 **외부** 이벤트로 처리한다. 따라서 '모든 효과가 피해 후 발동'하는 것은 아니다.
- 파생 공격의 스펙은 **효과 DA의 `OnHitEffects`로 새로 구성**한다. 부모 무기의 목록을 자동 상속하지 않으며, 목록이 비면 더 이상 효과가 파생되지 않는다.

---

#### 3. DT · DA · Actor · Component 데이터 모델

##### 3.1 기존 DT는 상품·밸런스의 색인

`DT_WeaponItem : FWeaponItemDataRow`는 기존 `ItemID`, 표시, 가격, 등급(이미 있는 상품 공통 필드 활용), `WeaponItemDataAsset` 참조, `WeaponType`을 유지한다. 업그레이드 레벨과 가격에 따라 다른 무기가 필요하면 서로 다른 **DT 행 → 같은 공격 방식 클래스와 다른 DA**를 가리키게 할 수 있다.

별도 `DT_WeaponEffects`는 **지금 만들지 않는다.** 서로 다른 효과마다 필요한 필드가 달라 거대한 널 값 테이블이 되기 쉽다. 효과별 DA로 행동과 자산 묶음을 관리한다. 수치가 많은 밸런스 작업에 들어가면 **업그레이드 단계별 수치만** DT/CurveTable로 분리할 수 있다.

##### 3.2 Weapon DA와 효과 DA의 **완전히 동일한 적중 효과 계약**

**필드 정의(최종):** `UPetWeaponItemDataAsset::OnHitEffects`, `UWeaponEffectDataAsset::OnHitEffects`, `FCombatAttackSpec::OnHitEffects`는 **모두 `FWeaponEffectBinding` 항목의 배열**이다. 첫 두 필드는 에디터에서 구성하는 읽기 전용 정의, 마지막 필드는 실행 중인 공격에 고정한 스냅샷이다. `ChildOnHitEffects`, `ScopedChildOnHitEffects`, `bCanTriggerRootWeaponEffects`는 **도입하지 않는다**.

`OnHitEffects`에는 `OnHitConfirmed`·`OnDamageApplied`·`OnKill`과 같이 **적중 결과에서 판정 가능한** 트리거만 허용한다. E/H처럼 적중 전후 별도 시점에 실행하는 효과는 **같은 `FWeaponEffectBinding`/`UWeaponEffectDataAsset` 타입**을 사용하되 무기 DA의 `EventEffects`에 둔다. 즉 타입은 공유하지만 이벤트 입력 시점은 구분한다.

```cpp
// 제안용 축약 명세. 완성된 컴파일 코드가 아님.
UENUM(BlueprintType)
enum class EWeaponEffectTrigger : uint8
{
    OnEquip, OnUnequip, OnAttackCommitted,
    BeforeDamage, OnHitConfirmed, OnDamageApplied,
    OnKill, OnSynergyChanged
};

UENUM(BlueprintType)
enum class EWeaponProcScope : uint8
{
    PerHitTarget,    // 대상마다 1회
    PerAttack,       // 루트 공격당 최초 유효 평가에서 1회만 추첨
    PerWeaponCooldown
};

USTRUCT(BlueprintType)
struct FWeaponEffectBinding
{
    GENERATED_BODY()

    UPROPERTY(EditDefaultsOnly)
    FName EffectId;

    // 같은 EffectDefinition/EffectId를 여러 항목에서 사용해도
    // Proc 판정을 서로 구분하는 바인딩 ID.
    UPROPERTY(EditDefaultsOnly)
    FName BindingId;

    UPROPERTY(EditDefaultsOnly)
    EWeaponEffectTrigger Trigger = EWeaponEffectTrigger::OnDamageApplied;

    UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0", ClampMax="1.0"))
    float Chance = 1.f;

    UPROPERTY(EditDefaultsOnly)
    EWeaponProcScope ProcScope = EWeaponProcScope::PerHitTarget;

    UPROPERTY(EditDefaultsOnly, meta=(ClampMin="0.0"))
    float CooldownSeconds = 0.f;

    UPROPERTY(EditDefaultsOnly)
    TSoftObjectPtr<class UWeaponEffectDataAsset> EffectDefinition;
};
```

실제 구현에서는 필요한 범위의 `TargetPolicy`, `AllowedAttackOrigin`, `SourceTag/TargetTag`, `ExecutionPriority`를 추가할 수 있다. **특정 `DeliveryType`이나 `AllowedWeaponTypes`의 허용 제한은 이번 개정에서 제외한다.** `UWeaponEffectDataAsset`의 파생 DA는 해당 Action에서만 의미 있는 필드를 가진다. `EffectId`는 편집기 목록의 바인딩 인스턴스 키와 구분하여 `BindingId`/`EffectOwnerId`와 함께 `PerAttack` 추첨 키를 안정적으로 구성하도록 한다(§13). **AoE 중복 횟수의 콘텐츠 정책에 해당하는 `MaxActivationsPerRootAttack` 같은 범용 제한 필드는 이번 개정의 필수 스키마에 두지 않는다.**

```cpp
// Data/PetWeaponItemDataAsset.h — 추가할 멤버의 축약 명세
// 현재의 기존 필드는 유지하고, 아래 둘을 새로 추가한다.

// 기본 공격이 실제 적중했을 때 평가하는 효과만 등록.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
TArray<FWeaponEffectBinding> OnHitEffects;

// 장착, 해제, 시너지 변경, 공격 실행, 피해 적용 전 등 비적중 시점.
// 효과 정의/바인딩 타입은 OnHitEffects와 동일하다.
UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
TArray<FWeaponEffectBinding> EventEffects;
```

`UPetFireWeaponItemDataAsset`에는 기존 발사체 클래스/속도/크기/개수만 유지한다. 레이저/근접 같은 자식 DA에는 공격 방식별 설정만 둔다. **무기 DA는 발사 순간 `OnHitEffects`를 새 공격 스펙에 넣고**, 이후 발사체·빔·근접 판정은 그 스펙을 운반한다.

**각 효과 DA에도 동일한 바인딩 형식의 선택적 `OnHitEffects`를 둔다.** 이것은 별도 '하위 효과' 자료형이 아니다. 폭발이 새 공격을 만들면 그 폭발 공격의 `OnHitEffects`에 폭발 DA의 값을 넣는다. 장판은 장판 틱마다 생성되는 공격에 장판 DA의 값을 넣는다. 단순 화상 부여 DA는 새 공격을 만들지 않고 `OnHitEffects`도 비어 종료한다.

```cpp
// Data/WeaponEffectDataAsset.h — 제안용 핵심 멤버
// 실제 헤더에서는 Engine/DataAsset.h 및 WeaponEffectTypes.h 포함
UCLASS(Abstract, BlueprintType)
class BORNTOENDURE_API UWeaponEffectDataAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    FName EffectId;

    // 이 효과가 새 공격/적중을 생성할 때 새 공격에 부여할 적중 효과.
    // 무기 DA의 OnHitEffects와 같은 항목 타입이며, 별도의 Child 타입이 아니다.
    // 비어 있거나 이 효과가 새 적중을 생성하지 않으면 추가 실행 없음.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
    TArray<FWeaponEffectBinding> OnHitEffects;
};
```

초기 버전은 효과별 독립 Trigger 그래프를 만들지 않는다. `OnHitEffects`에서는 `OnDamageApplied`를 기본으로 하며, 필요 시 `OnHitConfirmed`·`OnKill`을 같은 실행기로 처리한다. `EventEffects`에는 `OnEquip`·`OnUnequip`·`OnSynergyChanged`·`BeforeDamage`·`OnAttackCommitted`를 허용한다. 어긋난 Trigger는 에셋 검증 오류다. 실제로 새 적중을 발생시키지 않는 Terminal 효과에 `OnHitEffects`가 설정되면 데이터 실수로 보고 오류 처리한다.

##### 3.2.1 공격 실행 스펙: 동일한 데이터가 실제로 흐르는 위치

```cpp
// 제안용 축약 명세. 기존 FPetAttackInfo/FCombatDamageContext와의
// 실제 연결은 M01에서 기존 구조에 맞춰 조정한다.
USTRUCT(BlueprintType)
struct FCombatAttackSpec
{
    GENERATED_BODY()

    UPROPERTY()
    FGuid RootAttackId;

    UPROPERTY()
    TArray<FWeaponEffectBinding> OnHitEffects;

    // 최초 공격의 BeforeDamage 효과는 무기 EventEffects 중 해당
    // Trigger만 미리 결의하여 보관. 파생 공격에 자동 상속하지 않음.
    UPROPERTY()
    TArray<FWeaponEffectBinding> BeforeDamageEffects;

    // DamageSnapshot, SourcePetId, WeaponInstanceId, Origin,
    // AttackInstanceId, AssetLease 또는 활성 실행 컨텍스트 참조 등.
    // 실제 UPROPERTY/GC·스냅샷 공유 배치는 M01에서 결정한다.
};
```

- 최초 공격: `AttackSpec.OnHitEffects = Resolve(WeaponDA.OnHitEffects)`.
- 최초 공격의 피해 전 수정: `AttackSpec.BeforeDamageEffects = Resolve(Filter(WeaponDA.EventEffects, BeforeDamage))`. 무기 교체/발사체 비행 중에도 H의 기존 공격에 적용할 수 있도록 공격 생성 시점에 고정한다.
- 폭발 공격: `ExplosionAttackSpec.OnHitEffects = Resolve(ExplosionEffectDA.OnHitEffects)`.
- 장판 틱 공격: `AreaTickAttackSpec.OnHitEffects = Resolve(AreaEffectDA.OnHitEffects)`.
- 말단 화상: `ApplyStatus`만 호출하고 **새 공격을 생성하지 않음**. 이 경우 하위 검사도 시작하지 않는다.
- `Resolve`는 DA soft reference를 전투 전에 준비해 유효성 확인하고, 확률/스탯/업그레이드 값 등을 발동 정책에 맞게 고정한 스냅샷을 뜻한다. `BeforeDamageEffects`는 **동일한 바인딩 타입**이지만 적중 후 실행 목록이 아니므로 분리한다.
- **초기 구현은 `FWeaponEffectBinding` 값을 같은 타입으로 스냅샷**하되 **대상별 복사는 금지**한다. 폭발 한 번에 공격 Spec 하나를 준비하고 범위 대상에게 `const FCombatAttackSpec&`로 전달한다. `TArray` 반복 값 복사가 실제 병목으로 측정될 때에만 불변 스냅샷 공유 구조를 추가한다. 공격마다 다른 변경 가능한 상태는 공유 Spec 내부에 두지 않는다. `UObject`를 GC 추적되지 않는 포인터로 방치해서는 안 된다(§13).

##### 3.3 효과 정의 DA의 권장 하위 유형

| 효과 정의 | 실행 입력 필드 예시 | 게임플레이 구현체 |
|---|---|---|
| `UStatusWeaponEffectDataAsset` | `StatusDA`, 상태 적용 정책 | 기존 `UCombatStatusEffectComponent` 호출 |
| `UExplosionWeaponEffectDataAsset` | `RadiusCm`, `DamageScale`, `KnockbackStrength`, 대상 제한, LoS 정책 | 공통 순간 범위 실행. 일반적으로 별도 Actor 불필요 |
| `UAreaWeaponEffectDataAsset` | `AreaActorClass`, 반경 500cm, 지속 30초, 최초 공격 지연 1초, 틱 1초, 피해 계수, **소스·효과별 상한**. 화상 설정은 공통 `OnHitEffects` | `AWeaponDamageAreaActor` + 활성 장판 등록부. 독립 중첩·화상 재추첨·재적용은 §14 계약 준수 |
| `UExecutionWeaponEffectDataAsset` | 대상 타입 정책, 처형 면역 여부 | 수신자 제공 `Execute` 계약. 보상·사망 경로 재사용 |
| `UChainWeaponEffectDataAsset` | `JumpCount`, `JumpRadiusCm`, `DamageMultiplierPerHop`, 중복 대상 정책 | 공통 타깃 검색 + 순차 피해 실행 |
| `USpawnPickupWeaponEffectDataAsset` | `PickupActorClass`, 수명, 회복량 및 획득 대상 | `AHealingOrbActor` |
| `UCloudWeaponEffectDataAsset` | 대상별 스택 임계값, 최대 스택, 낙뢰 피해 스케일, FX | 대상 상태 기록 + 부착 Niagara |
| `UDamageModifierWeaponEffectDataAsset` | 대상 타입별 피해 배율 맵 | 피해 확정 전 수치 계산 |
| `UStatBonusWeaponEffectDataAsset` | `TArray<FStatModifier>` | `UPetStatComponent`에 SourceId로 등록·회수 |
| `USkillOverrideWeaponEffectDataAsset` | `SkillDA`, 특화 속성/시너지 조건, 우선순위 | P08의 액티브 스킬 resolver에 후보 등록·해제 |

초기에는 꼭 10개 C++ 클래스를 모두 만들 필요가 없다. **P07 시작 시** `Status`, `Explosion`, `DamageModifier` 세 행동만 제작해 검증하고, 각 후속 무기 요구 시 실행기와 DA를 추가한다. 신규 타입을 추가할 때 기존 무기별 코드는 변경하지 않는 것을 목표로 한다.

##### 3.4 표면 애셋: Niagara · Sound · Actor

```text
DT_WeaponItem (아이템 표시/획득/등급/가격)
  └─ WeaponItemDataAsset (공격 방식 클래스, 장착 외형, 공격 속성)
       ├─ Projectile 방식 전용 DA 데이터 (Class, Speed, Size...)
       ├─ 기존 WeaponPrimaryAssetIds (장착/사격 효과)
       ├─ EventEffects[] (장착/시너지/피해 전; E/H)
       └─ OnHitEffects[] (기본 공격 스펙에 설정)
            ├─ DA_WeaponEffect_ExplosionLarge (확률 10%)
            │    ├─ RadiusCm / DamageScale / Knockback / FX / SFX
            │    └─ OnHitEffects[] (폭발 공격 스펙에 설정)
            │         └─ DA_WeaponEffect_ApplyBurning (확률은 DA에서 설정; 예시 20%)
            │              ├─ StatusDA: DA_Status_Burning
            │              └─ OnHitEffects[]: 비어 있음 → 종료
            └─ 기타 독립 효과 (필요하면 추가)
```

| 자산 | 참조 방식 | 로드/해제 정책 |
|---|---|---|
| 무기 DA | 현행 DT의 `TSoftObjectPtr<UPetWeaponItemDataAsset>` 유지 | 지급·장착 준비 단계에서 로드 |
| 효과 DA | `TSoftObjectPtr<UWeaponEffectDataAsset>` 제안 | 장착 준비 시 **하위 효과 DA의 추이적 참조 폐포 전체**를 DFS/Bundle 정책으로 해소해 비동기 로드. 실패하면 기존 무기 보존 |
| 발사체/장판/구슬 BP 클래스 | 현재 발사체는 `TSubclassOf` 유지. 신규 종류가 많아지면 `TSoftClassPtr` 검토 | 전투 중 명중 콜백에서 동기 로드하지 않음. 사용 가능한 클래스만 spawn/pool |
| Sound/Niagara | 기존 `UEffectSubsystem`의 `FPrimaryAssetId` 사용 | 장착 준비 시 preload. 진행 중 발사체·지속 장판의 참조가 남아 있으면 임대 유지 |
| 일회성 FX | 위치 기반 Spawn (기존 경로) | FX 자체 수명 종료 시 정리 |
| 장판·구름 loop FX | **신규** `SpawnAttached/SpawnLoop`와 중단 핸들 개념 | Actor/대상 세대 종료·만료·레벨 정리 시 정지·해제 |

**중요:** 무기 Actor의 `EndPlay`에서 모든 FX를 곧바로 Unload하면, 그 무기가 쏜 탄이나 설치한 30초 장판이 아직 살아 있을 때 참조 수명 문제가 생길 수 있다. `AssetLease`/사용 카운트 또는 월드 효과 매니저의 활성이용자 수를 기준으로 마지막 이용자가 종료할 때 해제한다. 게임플레이 데이터 스냅샷과 시각자산 임대는 별개다.

하위 효과 DA·상태이상 DA·Niagara/Sound/사용할 BP 클래스 역시 **무기를 장착 준비하는 시점에 참조 그래프 끝까지 순회하여 함께 검증·비동기 로드**한다. 폭발이 처음 발동한 순간 `DA_WeaponEffect_ApplyBurning`을 동기 로드하지 않는다. 로드 완료를 공격 가능 조건으로 삼고, 이미 발사된 탄이나 생성된 장판은 자신의 하위 효과 **값 스냅샷과 안전하게 유지된 애셋 Lease**를 보유한다. `TSoftObjectPtr`의 존재만으로 메모리 상주를 보장한다고 가정하지 않는다. 구체적 실패·해제 정책은 §12에서 정의한다.

##### 3.5 데이터 에셋 입력 예시 — 동일 필드·동일 바인딩

| DA 또는 공격 | `OnHitEffects : TArray<FWeaponEffectBinding>` | `EventEffects : TArray<FWeaponEffectBinding>` | 실제 동작 |
|---|---|---|---|
| `DA_Weapon_A` | `{ExplosionLarge, OnDamageApplied, 0.10, PerAttack}` | 비어 있음 | 발사체 기본 공격에 폭발 항목을 부여 |
| `DA_WeaponEffect_ExplosionLarge` | `{ApplyBurning, OnDamageApplied, **확률 미확정**, PerHitTarget}` | 해당 없음 | 생성된 **폭발 공격**마다 동일 `OnHitEffects` 타입 사용 |
| `DA_WeaponEffect_ApplyBurning` | `[]` | 해당 없음 | 기존 Burning StatusDA 사용, 새로운 공격 생성 없이 종료 |
| `DA_Weapon_B` | `{CreateFireArea, OnDamageApplied, 0.30, PerHitTarget}` | 비어 있음 | 상한을 만족하는 유효 적중에서 확률 평가 후 장판 설치 |
| `DA_WeaponEffect_CreateFireArea` | `{ApplyBurning, OnDamageApplied, 0.20, PerHitTarget}` | 해당 없음 | 생성된 **장판 틱 공격**에서 매 대상·매 틱 새로운 20% 화상 판정. 성공 시 활성 화상 지속 시간 갱신 |
| `DA_Weapon_E` | `[]` | `{FireStatBonus, OnEquip}`, `{SkillCheck_OnEquip, OnEquip}`, `{SkillCheck_OnSynergy, OnSynergyChanged}` | 장착 패시브 등록 및 장착/시너지 변경 시 조건부 스킬 재평가. 두 SkillCheck는 **같은 SkillOverride DA** 참조 가능 |
| `DA_Weapon_H` | `[]` | `{NormalBossDamageModifier, BeforeDamage}` | 원본 공격의 피해 적용 전 배율 수정 |

중괄호는 **에디터 배열 요소의 필드 값 요약 표기**일 뿐 별도 구조체 이름이 아니다. `OnHitEffects`의 모든 항목은 동일한 `FWeaponEffectBinding`이다. `EventEffects`도 동일 타입을 사용한다. 폭발 DA의 `OnHitEffects`는 **폭발 효과를 실행하는 순간 추가로 검사하는 목록이 아니라, 그 효과가 생성한 공격의 적중 때 검사할 목록**이다. `BindingId`는 **동일 소유자 배열 내에서 유일한 안정적 바인딩 키**, `EffectId`는 효과의 의미/진단용 ID로 정의한다. 같은 효과 DA나 `EffectId`를 여러 바인딩에서 재사용할 수 있으며, 바인딩마다 별도 `BindingId`가 필요하다. `EffectOwnerId`는 Weapon DA 또는 Effect DA의 안정적인 소유자 식별자다. `OnUnequip`은 등록된 `SourceId`의 수정자와 스킬 후보를 반드시 회수한다.

##### 3.6 DT · DA · 공격 스펙 · Actor의 데이터 흐름

```mermaid
flowchart TD
    DT["DT_WeaponItem: 상품·등급·DA 참조"] --> WDA["Weapon DA: 무기 클래스·공격 방식 설정"]
    WDA --> W["ABaseWeapon 자식: 실제 공격 방식"]
    WDA --> HIT["Weapon DA: OnHitEffects"]
    HIT --> SPEC["기본 공격 FCombatAttackSpec"]
    SPEC --> DELIVERY["무기 OnAttack: 스펙 전달"]
    W --> DELIVERY
    DELIVERY --> R["공통 피격 처리"]
    R --> FX["효과 DA 실행·파생 공격 생성"]
    FX --> CHILD["효과 DA: OnHitEffects"]
    CHILD --> NEXT["새 FCombatAttackSpec"]
    NEXT --> R
```

| 데이터/객체 | 작성·소유 주체 | 실행 중 책임 | Actor 필요성 |
|---|---|---|---|
| `DT_WeaponItem` | 아이템 데이터 테이블 | Weapon DA/등급/상품 정보 선택 | 없음 |
| `UPetWeaponItemDataAsset` 및 공격 방식별 DA | 콘텐츠 제작자가 구성 | `WeaponClass`, 발사체 설정, `OnHitEffects`, `EventEffects` 제공 | DA 자체는 Actor 아님 |
| `ABaseWeapon`과 자식 | Pet이 장착한 무기 Actor | 공격 전달 방식 실행·현재 `OnAttack` 계약 유지 | 장착 무기 Actor |
| `FCombatAttackSpec` | Combat가 생성하고 발사체/효과 실행 주체가 보관 | 피해 값·출처·세대·`RootAttackId`·현재 `OnHitEffects`의 **값 스냅샷** | 구조체. Actor가 아님 |
| `UWeaponEffectDataAsset` (동일 기본 타입) | 효과 DA | 폭발/장판/상태 등의 타입별 실행 값과 **자기 `OnHitEffects`** 정의 | DA 자체는 Actor 아님 |
| `FCombatHitResolver`/`UWeaponEffectExecutor` | 전투 공통 C++ 코드 | 피격 결과 확정 및 적중 효과 디스패치 | 별도 게임플레이 Actor 불필요 |
| `ABaseEnemyCharacter`/아군 수신자 | 대상 Actor·Component | 실제 피해·저항·HP·상태·사망/회복 결과 | 기존 대상 Actor 사용 |
| `UEffectSubsystem` | 이펙트 관리 | Niagara/Sound 사전 로드, 일회/부착/루프 출력 | 폭발 효과용 게임플레이 Actor 필요 없음 |

**동일한 공격 스펙이라고 모든 공격 방식이 Actor를 가진다는 뜻은 아니다.** 발사체는 충돌까지 이동하므로 기존 `ABaseProjectile` Actor가 스펙을 운반하지만, 근접 Sweep/레이저 Trace는 무기에서 만든 `FCombatHitRequest`로 바로 공통 Resolver를 호출해도 된다. 폭발 역시 순간 범위 검색 뒤 대상별 Request를 만들어 같은 Resolver에 전달한다.

##### 3.7 효과의 월드 존재 여부에 따른 구현 선택

| 유형 | 예시 | 권장 구현 | 생성/종료·수명 책임 |
|---|---|---|---|
| **순간 범위 효과** | A 폭발 | C++ 범위 Overlap/Trace → 유효 대상별 피격 요청, 1회 Niagara/Sound | **폭발 전용 `AActor` 생성하지 않음**. 함수 종료 후 게임플레이 상태 없음 |
| 순간 대상 연결 | D 연쇄·G 낙뢰 | 대상 검색 → 대상별 공통 Resolver 호출 → 일회성 연결 Niagara/Sound | 전용 공격 Actor 불필요. 참조·세대 검사 필수 |
| 상태 적용 | 저등급 화상·중독·젖음 | `UCombatStatusEffectComponent::TryApplyStatus()` | 대상 Component가 상태 지속/만료 책임 |
| **지속 공간 효과** | B 화염장판 | `AWeaponDamageAreaActor` + 1초 Timer + 대상 검색 | **반드시 월드 Actor**. 30초 수명·타이머·충돌·루프 FX·풀 정리 |
| 획득 가능한 오브젝트 | F 회복 구슬 | `AHealingOrbActor` + 픽업 충돌/만료 | **월드 Actor**. 아군 획득·소비·회수 담당 |
| 대상 부착 상태·표현 | G 구름 스택 | 대상 Component의 스택 + 부착 Niagara | 게임플레이 구름 Actor는 기본 불필요; 대상 세대 종료 시 FX 정리 |
| 원래 공격 전달체 | 발사체·대포탄 | `ABaseProjectile` 및 포물선 파생 방식 | 비행·충돌·풀링 때문에 Actor 사용 가능 |
| 비지속 히트 판정 | 검 Sweep·레이저 Trace | `AMeleeWeapon`·`ABeamWeapon`에서 Sweep/Trace 결과 생성 | 별도 **피격 판정 Actor** 생성 필수 아님 |

**게임플레이 판정과 표현은 독립적이다.** Niagara의 외형 반경·재생 시간이 피해 반경이나 공격 주기를 결정하지 않는다. 폭발 데미지 범위는 효과 DA의 `RadiusCm`를 기준으로 C++ 충돌 조회를 수행하고, 동일 수치를 Niagara 사용자 파라미터에 반영하여 시각적으로 일치시킨다. `UEffectSubsystem`은 VFX/SFX를 담당하며 HP 변경을 직접 처리하지 않는다.

##### 3.8 공격 정보 스냅샷·수명 규칙

- **기본 공격:** `UPetCombatComponent::BuildAttackInfo()`가 현행 시점에 Pet 스탯/무기 속성/효과 바인딩을 확정한다. 현재 `OnAttack` 호출 계약을 통해 전달 방식 객체에 이동 또는 복사한다.
- **폭발:** 원래 타격이 보유한 Pet 출처와 공격 시점의 피해 스탯을 기반으로 **별도 폭발 공격 스펙**을 만든다. `OnHitEffects`는 원본 무기 목록이 아니라 **폭발 DA의 목록**이다.
- **장판:** 생성 시 Pet 출처·효과 DA·공격력/속성 스냅샷을 `AWeaponDamageAreaActor`가 보관한다. **생성 직후에는 공격하지 않고 1초 후 첫 공격**을 시작해 정상 조건에서 t=1..30초 총 30회 처리한다. 매 틱 새로운 `AttackInstanceId`/`ProcAttackScopeId`, 대상별 새 `AttackId`를 사용한다. `OnHitEffects`는 **장판 DA의 화상 목록**이며 매 틱 새로 확률 평가한다. 같은 적에 겹친 장판도 피해·추첨은 독립적이다.
- **발사체·장판·연쇄 공격:** 무기가 교체되거나 Pet Actor가 사라져도 이미 시작한 공격의 출처·효과 설정은 정책에 따라 유지되어야 한다. `TSoftObjectPtr`를 피격 순간 동기 로드하지 않고, 사전 로드/활성 임대와 GC가 추적하는 참조로 수명을 보장한다.
- **DoT:** 상태이상이 지속 피해를 생성할 때도 필요한 공격 출처·피해 정보는 가진다. 단, 기본적으로 `OnHitEffects=[]`이므로 화상 → 폭발 같은 원치 않는 무한 파생은 발생하지 않는다.
- **아군 대상:** 회복/버프 공격 역시 공통 요청/공격 스펙을 갖는다. 결과는 HP 감소가 아닌 `AppliedHealing`/`bBuffApplied` 등 별도 결과 필드로 표시하고 효과 발동 Trigger를 명시한다.

---

#### 4. 피해·적중 이벤트의 안정적인 공통 계약

##### 4.1 단계별 단일 흐름

1. Pet AI/Combat가 대상 선택, 공격속도, Pet 스탯 확인.
2. `BuildAttackInfo()`가 기본 피해, 치명타, 속성, **현재 공격의 `OnHitEffects` 스냅샷**, **RootAttackId** 확정. 무기 DA의 `EventEffects` 중 `BeforeDamage`는 별도 피해 전 이벤트에서 처리한다.
3. 장착된 `ABaseWeapon`의 **현행 `OnAttack()` 계약**을 통해 방식별 발사·스윙·빔 실행. `Attack()` 단일 진입점으로 바꾸는 것은 이번 필수 작업이 아니다.
4. 발사체 충돌·근접 Sweep·레이저 Trace·폭발 범위 검색·장판 주기 조회 중 어떤 방식으로 대상이 정해져도 **동일한 `FCombatHitRequest + FCombatAttackSpec`**을 만들어 공통 `FCombatHitResolver::ResolveHit()`에 전달한다.
5. Resolver가 대상 정책·중복 ID·활성화 세대를 확인한다. **기본 수치 → 공격자 속성 보너스(E 가산) → 치명타 → `BeforeDamage`(H 등) → 피격자 방어력·속성 저항 → 보호막·HP** 순서로 계산한다. 파생 공격은 `BeforeDamageEffects`를 명시적으로 설정하지 않았다면 비어 있다. 실제 함수 분리는 현재 피해 계산 로직과 대조해 중복 곱셈 없이 정한다(§15).
6. Resolver가 대상의 기존 `TakeDamage` 또는 회복/버프 수신 계약을 호출한다. **피격 대상은 자신의 피해·HP·저항·사망·회복만 처리**하고 `OnHitEffects`를 직접 순회하지 않는다. 피해 결과는 풀 반환/파괴 이전에 확정한다.
7. Resolver는 수신자 결과로 `FCombatHitResult`를 얻어 **공통 `UWeaponEffectExecutor::HandleResolvedHit(HitResult, AttackSpec)`**을 호출한다. 최초·파생 적중 모두 **같은 `AttackSpec.OnHitEffects`만** 검사한다. 배열이 비었거나 Trigger 조건을 만족하지 않으면 종료한다.
8. 폭발·장판·연쇄 등 실행된 효과가 **새 적중**을 만들면 효과 DA의 `OnHitEffects`로 **새 `FCombatAttackSpec`**을 구성하고, 동일한 Resolver 4번으로 다시 진입한다. 새 대상별 `AttackId`를 부여하며 공통 `RootAttackId`를 유지한다. 원래 무기 효과 목록은 복사하지 않는다.
9. 대상의 사망 확정 결과에 해당하는 `OnKill`은 중복 없이 한 번만 전달한다. 상태이상 DoT의 공격 스펙은 기본적으로 `OnHitEffects=[]`이므로 무기 효과를 재발동하지 않는다.

##### 4.2 기존 `FCombatDamageContext`·`FPetAttackInfo` 확장 제안

| 필드 | 의미 | 필요성 |
|---|---|---|
| `RootAttackId : FGuid` | 한 번의 기본타(멀티샷 전체 포함) 및 모든 후속 결과의 **기원** 식별 | 결과·보상·로그 계보. 즉시 파생 효과의 기본 ProcGroup 출처 |
| `AttackInstanceId : FGuid` | 각 발사체/폭발/장판 틱 등 **공격 방출 단위** 식별 | 장판의 각 초별 공격을 동일 초기 무기 공격과 구분 |
| `ProcAttackScopeId : FGuid` | 동일 `PerAttack` 추첨 상태를 공유할 **논리적 공격 범위** | 기본타와 즉시 파생은 기본적으로 Root 기반, 장판은 **각 틱마다 새 값**. 출처 계보와 추첨 범위 분리 |
| `CascadeId : FGuid` | 한 차례의 즉시 파생 처리 묶음 식별 | 런타임 생성 수·피격 수·깊이 예산을 장판 수명 전체와 구분 |
| `AreaInstanceId : FGuid`, `AreaTickIndex : int32` | 현재 장판 인스턴스·틱 식별 | 중복 시도 구분, 디버깅, 풀 재사용 안전 |
| `AttackId : FGuid` | **개별 대상 피해 적용** 식별. 기존 필드의 정확한 의미를 명세 | 같은 대상으로 다른 탄/연쇄타가 각각 정상 판정되는지 제어 |
| `SourcePetInstanceId`, `SourcePetRowName` | Pet 고유 식별과 보상 귀속 | 무기 교체·Pet 파괴 이후 스냅샷 유효성 |
| `WeaponInstanceId : FGuid` | 장착 아이템 인스턴스 구분 | 무기 교체 시 쿨타임·이전 효과 구분 |
| `Target : FCombatTargetRef` | 대상 약참조와 활성화 세대 | 풀 재사용된 몬스터를 새 대상으로 오인하지 않음 |
| `Origin : ECombatAttackOrigin` | BasicAttack/AreaTick/DamageOverTime/EffectChild 등 | 로그·대상 정책·DoT 재부착 차단용. **효과 목록을 선택하는 용도가 아님** |
| `AttackSpec.OnHitEffects` | **현재 공격만의** `FWeaponEffectBinding` 해석 결과 스냅샷 | 모든 적중에서 똑같이 읽음. 최초 공격은 무기 DA에서, 파생 공격은 해당 효과 DA에서 설정 |
| `AttackSpec.BeforeDamageEffects` | 무기 `EventEffects`에서 선별한 피해 전 바인딩 스냅샷 | H의 초기 탄도 비행 중 무기 교체에도 동일 적용; 파생 공격에 자동 상속하지 않음 |
| `EffectDepth`, `CascadeBudgetHandle` | 비정상 참조·대상 수 폭증에 대비한 **즉시 연쇄 단위** 예산 | 장판 30초 동안 같은 Root를 유지해도 예산은 틱별 독립 할당 |
| `Snapshot` | 공격 생성 시점의 피해 스탯과 적용 가능한 효과 정의/수치 | 비행 중 강화·교체 후 결과 흔들림 방지 |

`FCombatAttackSpec`은 `FPetAttackInfo` 안에 넣거나 기존 Context의 공통 부분을 별도 구조체로 뽑아 참조하도록 설계한다. 같은 값이 `FPetAttackInfo`, `FCombatDamageContext`, 발사체 세 곳에 서로 다른 상태로 중복 보관되지 않도록 **소유권/스냅샷 시점**을 M01에서 확정한다. `OnHitEffects`에는 **공격이 실행될 때 결의한 값**을 넣되, 각 `OnHitConfirmed`/`OnDamageApplied`의 대상별 성공·실패 판정은 **피격 시점**에 수행한다.

`FCombatHitResult` (신규 개념)에 `TargetRef`, `HitLocation`, `AppliedDamage`, `AppliedHealing`, `bBuffApplied`, `bKilled`, `bWasEligibleTarget`, `DamageEventId`, `RootAttackId`를 담아 전달한다. **적 사망으로 풀 반환이 동기 실행될 수 있으므로**, 결과는 대상이 살아 있을 때 확정한 값으로 만들어야 한다. 반환 이후 `AActor*`에서 HP·사망 여부를 다시 읽어 결과를 추정하지 않는다. 실제 구현에서는 수신자가 결과를 생성하는 전용 함수 또는 사망 전 값 스냅샷 콜백을 채택한다. `OnDamageApplied`의 기본 조건은 **실제 양수 피해**이고, `OnHitConfirmed`는 유효 접촉 여부를 따로 본다. 상태 부여에 필요한 대상 생존 조건은 **효과별로** 검증한다.

기존 `ABaseEnemyCharacter::TakeDamage`의 `float` 반환 계약을 즉시 제거하지 않는다. 초기에는 기존 `TakeDamage`를 호출하는 **작은 어댑터**를 Resolver 내부에 둔다. 다만 `float` 반환값만으로 사망·풀 세대·실제 회복 등 모든 결과를 판정할 수 없으므로, **수신자가 사망/풀 반환 전에 결과를 기록하는 경로**를 별도로 마련한다. 기존 일반 UE `ApplyDamage` 호출 경로도 계속 통과시켜 회귀 테스트한다. `FCombatHitResolver`는 피격·후속 효과의 **호출 순서 조정자**이고, 무기별 효과 계산기는 `UWeaponEffectExecutor`이며, 대상의 HP 처리 함수가 아니다.

###### 공격·피격 데이터 구조의 구체 계약

| 단계 | 구조체 | 최소 보유 데이터 | 소유·수명·주의점 |
|---|---|---|---|
| 공격 생성 | `FCombatAttackSpec` | `RootAttackId`, Pet/무기 출처, 속성·크리티컬·피해/회복 스탯 스냅샷, 대상 정책, `OnHitEffects`, `BeforeDamageEffects` | 발사체/무기 실행체/장판에 **값 스냅샷** 보관. 비행 중 원본 무기 DA 값 변경 영향 방지 |
| 각 타격 시도 | `FCombatHitRequest` | `AttackId`, 대상 약참조 및 활성 세대, 적중 위치·법선·충돌 정보, 명중 방식 `Origin` | 대상별로 생성. `AttackSpec`을 별도 인자로 전달하여 스펙 전체를 요청마다 불필요하게 복사하지 않음 |
| 수신자 처리 | 기존 `FCombatDamageEvent`/수신 계약 | 공격 스펙에서 뽑은 피해량·속성·출처, 피해 전 수정치 | 기존 `TakeDamage`의 호환 어댑터 유지. Enemy는 **효과 목록 자체를 순회하지 않음** |
| 수신 결과 | `FCombatHitResult` | 적격성, 실제 피해/회복, 처치 여부, 대상 세대, 피격 지점, ID | **수신자 사망·풀 반환 전에 확정한 값**. Actor를 다시 읽지 않고 후속 효과 조건에 사용 |
| 효과 후속 | 신규 `FCombatAttackSpec` | 부모 출처/RootAttackId 스냅샷 계승, **현재 효과 DA의 `OnHitEffects`** | 폭발/장판/연쇄 등만 필요 시 생성. 원본 무기 목록은 계승하지 않음 |

`AttackId`는 하나의 공격/한 대상에게 발생한 **개별 피해 적용 식별자**로 사용하고 `RootAttackId`는 원본 발사/스윙에서 생성된 전체 파생의 공통 계보로 유지한다. **추첨의 실제 공유 키는 `ProcAttackScopeId`**를 사용한다. 최초 기본타에서는 `ProcAttackScopeId=RootAttackId`이고, 장판에서는 매 틱 새 Scope를 부여한다. 따라서 장판 화상은 30초 동안 캐시되지 않으며, 무기 한 번의 멀티샷 Proc는 공유 상태에서 한 번만 추첨한다. 구체 `USTRUCT` 필드 배치는 현행 `FPetAttackInfo`와 `FCombatDamageContext`의 직렬화/복사 경로를 분석한 뒤 **중복 없이** 결정한다.

##### 4.3 아주 중요한 이중 ID·확률 정책

- `RootAttackId`: 최초 기본타에서 발급하여 파생 계보에 보존한다. **지속형 장판의 30초 동안 모든 틱을 한 번의 추첨으로 취급하지 않는다.**
- `AttackInstanceId`: 발사체·폭발 방출·장판 틱 등 실제 공격 단위를 식별한다.
- `ProcAttackScopeId`: 동일한 `PerAttack` 추첨 캐시를 공유할 논리적 공격 단위를 식별한다. 기본타/멀티샷은 `RootAttackId`, 장판은 **각 틱마다 새 값**을 사용한다.
- `AttackId`: 적용 대상·개별 타격마다 유일하게 발급한다. 이미 같은 대상에 같은 ID를 사용하면 `AppliedAttackIds`가 2차 피해를 거부할 수 있다.
- `EffectOwnerId + BindingId`: 같은 Effect DA를 재사용하더라도 Binding마다 독립 추첨한다. 표시용 `EffectId`만을 유일 캐시 키로 취급하지 않는다.
- `ProcScope=PerAttack`: A의 멀티샷 등 동일 `ProcAttackScopeId`에서 **성공/실패 포함 최초 유효 평가 1회만** 추첨한다.
- `ProcScope=PerHitTarget`: 상태이상처럼 같은 공격의 각 타깃에 별도 확률 적용. **장판은 매 틱 새 공격이므로 이미 상태이상인 대상도 매 틱 재추첨**한다.
- 파생 공격은 **자기 `FCombatAttackSpec.OnHitEffects`에 설정된 효과만** 평가한다. 별도 Root/Child 실행 플래그는 없다. DoT는 기본적으로 `OnHitEffects=[]`인 공격 스펙을 사용하며, B의 장판 피해는 **DoT 상태 틱과 구분된 AreaTick 공격**으로서 화상 목록을 명시적으로 가진다.
- `ProcScope=PerAttack`은 단순히 '최대 1회 성공'이 아니라 **`ProcAttackScopeId + EffectOwnerId + BindingId` 기준으로 최초 유효 평가 때 성공 여부와 관계없이 추첨 1회만** 수행한다. 실패 후 동일 Scope의 다른 발사체가 적중해도 재추첨하지 않는다. 동일한 Effect DA를 여러 무기/효과가 재사용할 경우 EffectOwner를 구분한다.

**최종 확률 판정 소유권은 하나로 고정한다.** 신규 공통 효과 경로에서는 **`UWeaponEffectExecutor`가 Binding의 `Chance`를 1회 판정**하고 성공했을 때 `TryApplyStatus`에는 `FCombatStatusApplication.Chance=1.0`으로 적용 요청을 보낸다. 따라서 15% 화상 바인딩은 15%를 딱 한 번만 추첨하며 상태 컴포넌트의 내부 15% 추첨과 곱해져 2.25%가 되는 오류가 없다. **M00 기준선과 M01~M03의 미이전 항목은 기존 컴포넌트 단독 추첨을 유지**하고 신규 경로가 활성화된 경우에만 Executor 단독 추첨으로 전환한다. 전환 전후 동일 시드·유효 타격에 대한 발동 분포를 회귀 테스트한다. 상태이상 면역/수신 정책은 확률 발동 성공 이후에도 별도로 거부할 수 있다.

`UCombatStatusEffectComponent`의 현재 `TryApplyStatus()`는 `Origin == DamageOverTime`을 거부하므로, B의 장판 틱은 기존 화상 DoT와 혼동하지 않도록 **명시적 AreaTick 이벤트**를 두고 `Origin=AreaTick`으로 전달해야 한다(기존 enum에 없으면 M01에서 추가). 장판 틱 공격의 `OnHitEffects`에는 **장판 효과 DA의 화상만** 설정한다. 장판 틱마다 원래 무기의 30% 장판 생성 효과를 복사하거나 재발동하지 않는다. 활성 화상에 대해서도 Executor는 `PerHitTarget` 확률을 판정하고, 성공하면 Component가 지속 시간을 갱신하며 기존 DoT 타이머를 유지한다(§14.4).

##### 4.4 피해·회복·버프 수신 계약

공격 방식과 대상 정책을 분리해 `Enemy`, `Ally`, `Self`, `Any`를 지원한다. 레이저도 아군 회복에 쓸 수 있고, 포물선 투사체도 적에게 피해를 줄 수 있다. 기존 적 전용 유효성 검사 `IsValidAttackTarget()`은 `CanTarget(Target, Policy)` 성격으로 확장한다.

실행 결과에 따라 `ICombatDamageReceiver`(또는 기존 `TakeDamage` 어댑터), `ICombatHealable`, `ICombatBuffReceiver` 같은 좁은 기능 계약을 선택한다. 회복을 **음수 `TakeDamage`**로 구현하지 않는다. `Heal`은 실제 회복량·최대 HP·Downed 정책을 별도로 검사한다. `ApplyStatus`도 적군 피해 전용으로 고정하지 않으며, 대상의 상태이상 컴포넌트를 재사용한다.

##### 4.5 동일한 `OnHitEffects` 실행 계약과 종료 규칙 (최종 확정)

**콘텐츠 작성 규칙**

1. 최초 공격 생성 시 무기 DA의 `OnHitEffects[]`를 현재 `FCombatAttackSpec.OnHitEffects[]`로 고정한다. 장착·시너지·피해 전 효과는 `EventEffects[]`에서 각각의 이벤트로 실행한다.
2. **모든 적중**은 해당 타격과 함께 전달된 `AttackSpec.OnHitEffects[]`라는 **하나의 경로로만** 처리한다. `Root/Child`에 따라 서로 다른 배열을 선택하지 않는다.
3. 폭발 등 **새 적중을 만드는 효과**는 자신의 DA의 `OnHitEffects[]`를 새 공격 스펙에 설정한다. 새 공격이 적중하면 2번과 **동일한 함수**를 호출한다.
4. 현재 공격의 `OnHitEffects[]`가 비었거나, 효과가 새 적중을 생성하지 않으면 종료한다. 화상 같은 상태 부여는 말단으로 취급하고 이미 부여된 상태의 DoT는 새로운 적중 효과 평가를 발생시키지 않는다.
5. 효과 간 참조는 반드시 종료되는 비순환 계층으로 작성한다. 서로 다른 부모가 같은 말단 DA를 참조하는 **공유는 허용**한다.
6. 폭발·범위 피해의 대상 수가 많아도 각 대상은 `FCombatTargetRef` 세대를 검증하고 폭발 1회당 최대 1회만 피해를 받는다. 원래 직접 적중한 적도 폭발 범위에 남아 있다면 별도의 폭발 피해·화상 대상으로 포함될 수 있다.

**실행기 의사 코드**

```cpp
// 개념·호출 순서를 설명하는 의사 코드. 현행 C++ 프로젝트에 즉시 붙이는 코드는 아님.
void HandleResolvedHit(const FCombatHitResult& Hit, const FCombatAttackSpec& Attack)
{
    if (!Hit.bWasEligibleTarget || Attack.OnHitEffects.IsEmpty())
    {
        return;
    }

    for (const FWeaponEffectBinding& Effect : Attack.OnHitEffects)
    {
        // OnDamageApplied는 AppliedDamage > 0을 검사. 생존 조건은 ApplyStatus 등 필요한 Action에서 검사.
        // OnHitConfirmed는 피해 0인 유효 접촉도 허용할 수 있다.
        // 신규 공통 경로의 모든 Binding Chance는 Executor에서 딱 한 번 판정.
        // ApplyStatus 성공이면 TryApplyStatus(Chance=1.0) 요청.
        if (!TryPassEffectConditions(Effect, Hit, Attack))
        {
            continue;
        }

        // 폭발/장판/연쇄는 필요할 때 새 FCombatAttackSpec을 생성하고
        // NewAttack.OnHitEffects = Effect.Definition->OnHitEffects로 설정.
        // 새 타격이 확인되면 다시 HandleResolvedHit를 사용한다.
        // 화상·회복처럼 새 타격을 만들지 않으면 여기서 종료.
        ExecuteEffect(Effect, Hit, Attack);
    }
}
```

의사 코드에서는 공통 `FWeaponEffectBinding`을 그대로 순회한다. 실제 실행 시 soft DA 참조는 **이미 사전 로드된 효과 DA로 안전하게 결의**해야 하며, 전투 중 동기 로드를 발생시키지 않는다. `HandleResolvedHit`은 피해 수신 결과가 확정된 다음 호출된다. B 장판은 1초 틱마다 자신이 가진 공격 스펙으로 유효 적중을 만들고 위 함수를 그대로 호출한다. 처형·회복 등 실제 피해 결과가 없는 Action은 해당 Action의 종료 계약을 따른다.

**순환 참조·예외 방어:** 에디터 검증/Automation에서 효과 DA의 `OnHitEffects` 참조를 DFS로 방문하여 현재 경로에 같은 DA가 다시 나오면 오류로 거부한다. 전역 방문 집합으로 공유 말단을 잘못 금지하지 않는다. 실행 중에는 **즉시 `CascadeId`당** 파생 깊이·파생 Spec 생성 수·총 피격 요청 수·단일 AoE 대상 수를 제한한다(§16). 30초간 반복하는 장판의 각 틱은 별도 Cascade 예산으로 평가하며 하나의 `RootAttackId` 전체에 30초 분량의 공격을 누적 제한하지 않는다.

##### 4.6 공통 피격 Resolver — 호출 지점과 실행 순서

```cpp
// 설계 검증용 의사 코드. 기존 TakeDamage 오버라이드 및 타입에 맞춰 구현 필요.
FCombatHitResult FCombatHitResolver::ResolveHit(
    const FCombatHitRequest& Request,
    const FCombatAttackSpec& Attack)
{
    // 모든 공격 방식이 똑같이 통과하는 검증 경로.
    if (!ValidateTargetAndGeneration(Request, Attack))
    {
        return MakeRejectedHitResult(Request, Attack);
    }

    // H처럼 실제 피해가 결정되기 전에 실행할 효과.
    const FCombatHitRequest Adjusted = ApplyBeforeDamage(Request, Attack);

    // 적/아군 수신자 계약 호출. 수신자가 실제 피해/회복/사망 결과를 확정.
    // 사망 시 풀로 반환되기 전에 결과를 스냅샷으로 저장해야 함.
    FCombatHitResult Result = ApplyToReceiverAndCaptureResult(Adjusted, Attack);

    // 수신자 안에서 무기 효과를 순회하지 않는다.
    // 비어 있는 목록은 즉시 종료. 각 바인딩의 Trigger 조건은 실행기가 확인.
    UWeaponEffectExecutor::HandleResolvedHit(Result, Attack);
    return Result;
}
```

이는 새 `AActor`나 새 `UWorldSubsystem`을 요구하는 코드가 아니다. 우선 `Combat/CombatHitResolver.{h,cpp}`에 **공통 C++ 흐름**으로 만들 수 있다. 실행기의 실제 배치(기존 Component 메서드, 독립 UObject, 순수 서비스)는 현재 소스의 의존 관계를 분석해 M01에서 확정한다. `UWeaponEffectExecutor::HandleResolvedHit`은 여기서 **역할상 호출되는 API의 제안명**이며, 아직 구현된 함수가 아니다.

```mermaid
flowchart TD
    A["PetCombat: BuildAttackInfo·효과 스냅샷"] --> B["ABaseWeapon 자식: OnAttack"]
    B --> C["Projectile 충돌 또는 Sweep·Trace"]
    C --> D["FCombatHitRequest + FCombatAttackSpec"]
    D --> E["공통 FCombatHitResolver"]
    E --> F["대상 수신자: 실제 피해·회복·사망"]
    F --> G["FCombatHitResult 확정"]
    G --> H["UWeaponEffectExecutor: OnHitEffects 검사"]
    H --> I{"파생 공격 발생?"}
    I -- "아니요" --> Z["종료"]
    I -- "예" --> J["효과 DA의 OnHitEffects로 새 공격 스펙"]
    J --> D
```

**핵심 불변식:** 어떤 클래스가 최초 공격을 시작했는지, 발사체 Actor가 있었는지, 폭발이 Trace만 사용했는지와 무관하게 **`ResolveHit(Request, AttackSpec)` → 수신자 결과 확정 → `HandleResolvedHit(Result, AttackSpec)`**의 순서는 동일하다. 적중 효과가 없는 공격도 같은 Resolver에 진입하되 빈 배열이므로 후속 실행이 없다.

##### 4.7 효과별 월드 실행 흐름 — Actor 없는 폭발 vs Actor 장판

###### A 폭발: 별도 폭발 Actor 없음

```mermaid
flowchart TD
    A["A 기본타 HitResult"] --> B["폭발 효과 10% 성공"]
    B --> C["Explosion DA의 RadiusCm·피해·넉백 확인"]
    C --> D["월드에서 Sphere Overlap·필요 시 Trace"]
    D --> E["폭발 AttackSpec 1개 + 대상별 HitRequest"]
    E --> F["동일 Resolver: 폭발 피해·HitResult"]
    F --> G["폭발 AttackSpec.OnHitEffects: 화상"]
    G --> H["양수 피해·생존 대상에 화상 판정 후 종료"]
    C --> I["Niagara + Sound 1회 재생"]
```

폭발 효과는 **반경 검색과 피해 요청을 호출하는 함수/Action**으로 충분하다. 새 폭발 게임플레이 Actor의 Spawn/Destroy/Pool은 하지 않는다. Niagara/Sound 재생 객체가 엔진 내부적으로 생성될 수 있다는 사실과 **폭발 공격용 `AActor`를 만들어야 한다는 것**은 다르다. VFX는 피해 계산의 권위자가 아니다.

###### B 장판: 월드 Actor가 공격 주기·수명을 보유

```mermaid
flowchart TD
    A["B 기본타 HitResult"] --> B{"장판 슬롯 여유·30% 판정 성공?"}
    B -- "아니요" --> Z["장판 생성 생략"]
    B -- "예" --> C["슬롯 예약 후 장판 Actor 활성화 시도"]
    C --> D{"스냅샷·Lease·FX 준비 성공?"}
    D -- "아니요" --> Y["예약 반납·부분 생성 정리"]
    D -- "예" --> E["생성 직후 피해 없음·1초 뒤 첫 Timer"]
    E --> F["매 틱 원형 범위 대상 조회"]
    F --> G["새 틱 공격 Scope + 대상별 HitRequest"]
    G --> H["동일 Resolver: 틱 피해·HitResult"]
    H --> I["양수 피해·생존 대상의 화상 20% 새 추첨"]
    I --> J{"30번째 공격 완료?"}
    J -- "아니요" --> F
    J -- "예" --> K["Timer·FX·Lease·상한 슬롯 정리 후 Actor 회수"]
```

장판은 30초간 **위치·반경·주기·진행 시간·FX 핸들·출처 스냅샷·상한 슬롯**을 실제 월드에 유지해야 하므로 Actor가 맞다. **최초 피해는 1초 뒤**, 정상적으로 유지되면 t=1..30초에 30회 공격한다. 1초 틱마다 같은 Actor가 별도의 **공격 인스턴스/추첨 Scope/타격 ID**를 사용한다. `OnHitEffects`는 장판 DA에서 가져오며 B무기의 **30% 장판 생성 효과는 다시 전달하지 않는다**. 장판끼리 범위가 겹쳐도 각 Actor가 독립 피해·독립 화상 추첨을 수행한다. Actor의 존재와 적중 효과 체계의 데이터 타입은 독립이다.

---

#### 5. A~H 무기별 구체 기획

**확정되지 않은 값에 대한 공통 가정:** A의 `1000`, B의 `500`은 **반경(cm)** 으로 임시 정의했다. UE 기본 단위에서 1000cm=10m, 500cm=5m다. 사용자가 지름을 뜻했다면 값을 절반으로 바꿔야 한다. 피해 계수·밀어내기 세기·회복량·구름 임계값은 아래 예시 값이 아닌 *디자인 파라미터*로 유지한다.

| 무기 | Trigger / 확률 | 효과 데이터 | 월드/상태 구현 | 핵심 정책 |
|---|---|---|---|---|
| 저등급 | `OnDamageApplied` / 각 DA에 지정 | `StatusDA`, `Chance`; 하위 목록 비어 있음 | 기존 상태이상 컴포넌트 | 기존 P05 의미 보존; 말단 효과로 종료 |
| A | `OnDamageApplied` / **0.10** | `ExplosionRadiusCm=1000`, `DamageScale`, `KnockbackStrength`; **폭발 DA의 `OnHitEffects`에 화상 선택** | 순간 범위 조회 + Niagara/Sound | **PerAttack** 폭발, 폭발 공격의 `OnHitEffects`를 범위 적마다 검사, 최초 무기 효과 재발동 없음 |
| B | `OnDamageApplied` / **0.30** | `RadiusCm=500`, `Lifetime=30s`, `InitialDelay=1s`, `TickInterval=1s`, 장판 DA `OnHitEffects` 화상 **0.20** | `AWeaponDamageAreaActor` + 장판 슬롯 관리자 | **최대 개수** 내에서 장판별 독립 피해; t=1~30초 총 30회; 매 틱 대상별 화상 재추첨·기존 화상 지속 시간 갱신; 장판 재생성 없음 |
| C | `OnDamageApplied` / **0.005** | `ExecutePolicy`, 대상 분류 조건 | 직접 처형 실행 | 현 HP와 무관한 처형. 기존 사망/보상 1회 경로 사용, 대상 면역 정책 별도 |
| D | `OnDamageApplied` / 기본 **1.0** | `JumpCount=2`, 추후 4/8, `JumpRadiusCm`, 감소 계수 | 대상 검색 + 직접 피해 + 순간 FX | 최초 적 다음 **2회 추가 점프**. 부모 D 재발동 없음; 필요할 때 체인 DA의 말단 Child만 평가 |
| E | `OnEquip` / 1.0, `OnSynergyChanged` | FireDamageBonus +0.30, Fire 5+ 및 Pet Fire 특화 조건, `SkillDA` | Pet 스탯 Source와 P08 액티브 스킬 슬롯 | 패시브는 상시 적용, 스킬 변경은 조건 만족 시만 |
| F | `OnDamageApplied` / **0.20** | `HealingOrbClass`, 치유량·수명·픽업 정책 | `AHealingOrbActor` 풀 | 적중 위치 근처 드롭. 획득은 아군만; 치유량·Downed 대응 정의 필요 |
| G | `OnDamageApplied` / **0.10** | 구름 스택·기준·낙뢰 피해율·젖음 StatusDA | 대상별 누적 상태 + 부착 Niagara | 쌓일 때 젖음, 기준 도달 후 다음 유효 발동에서 낙뢰. 풀 세대 변화 시 초기화 |
| H | `BeforeDamage` / **1.0** | `NormalMonsterMultiplier=3.0`, `BossMultiplier=0.5` | 순수 데미지 수정 | 일반 몬스터 **+200%=3배**, 보스 **기존의 50%=0.5배**. 후처리 proc가 아님 |

##### A. 대형 폭발·넉백

1. 발사체가 적 1명을 적중시키고 기존 `TakeDamage`가 실제 양수 피해를 확정한다.
2. 같은 `ProcAttackScopeId + EffectOwnerId + BindingId`로 이미 평가했는지 확인한다. A의 기본 공격 `ProcAttackScopeId`는 `RootAttackId`와 같고, 10% 추첨 실패도 캐시에 남는다.
3. 10% 판정 성공 시 탄의 **충돌 위치**에서 반경 1000cm 구체 범위 검색.
4. `TSet` 등으로 Actor 중복 제거, 적군·유효 세대·최대 대상 수·벽 차단 정책 검증.
5. **폭발 DA의 `OnHitEffects`를 갖는 `ExplosionAttackSpec`**을 새로 만든다. 각 대상에게 새 `AttackId`, 동일 `RootAttackId`, `Origin=EffectChild`를 부여해 2차 피해를 적용한다. **최초 직격 대상도 아직 살아 있고 범위 안이라면 폭발 피해를 추가로 받는다**(직격과 폭발은 서로 다른 타격; 폭발 내에서는 1회만).
6. 유효 생존 대상에 밀어내기 처리. `ACharacter`는 이동/Launch 방식 등과 전투 밸런스에 맞게 구현하며, 물리 시뮬레이션 없는 Capsule에 단순 `AddImpulse`만 호출하는 것으로 끝내지 않는다.
7. 모든 타격과 동일한 `HandleResolvedHit(Hit, ExplosionAttackSpec)`으로 **`ExplosionAttackSpec.OnHitEffects`만** 폭발 피해가 적용된 적마다 평가한다. A 복합 예시에서는 `DA_WeaponEffect_ApplyBurning`을 통해 `DA_Status_Burning` 부여. 화상 확률은 미확정이므로 예시 20%를 사용할 경우 `0.20`을 명시하고 한 번만 추첨한다. 화상은 새 적중을 만들지 않고 `OnHitEffects`도 비어 여기서 종료.
8. `UEffectSubsystem`에서 폭발 Niagara/Sound 1회 실행.

**주의:** `UGameplayStatics::ApplyRadialDamage`는 편리하지만 현행 커스텀 `FCombatDamageEvent`의 Pet 출처·활성 세대·루트 공격 ID를 그대로 전달하는 계약이 아니다. 현재 프로젝트에서 통계·저항·상태 경로를 확실히 유지하려면 **범위 대상 검색 후 대상별 커스텀 피해 전달**이 더 안전하다. 폭발 VFX 크기는 게임플레이 반경과 동기화한다.

##### B. 30초 화염장판

- 위치: 원래 적의 바닥을 향해 짧은 수직 트레이스로 바닥 위치 확정(실패 시 안전 정책 적용).
- 생성: `AWeaponDamageAreaActor`에 `Radius=500cm`, `Lifetime=30s`, `Interval=1s`, **`FirstTickDelay=1s` 고정**. 생성 직후 공격 금지.
- 개수 상한: **[권장 기본안] 동일 Pet·동일 장판 효과당 최대 3개, 월드 전체 최대 48개**. 기획상 상한의 존재는 확정이며 실제 숫자는 부하 테스트로 조정. 슬롯이 가득 차면 새 장판 생성을 거부하고 기존 30초 수명은 그대로 보장한다. 겹친 장판의 병합·대체·피해 상쇄는 하지 않는다.
- 피해: 장판이 만들어질 당시 **설치 Pet의 공격력·Fire 보너스·치명타 정책을 스냅샷**으로 보관. 이후 Pet이 장비를 바꿔도 기존 장판 피해는 변하지 않는다.
- 각 틱: 장판 안의 적을 조회, **같은 장판의 같은 틱 내부에서는 대상 중복 제거**, 최대 대상 수만큼 피해. **다른 장판과는 중복 제거를 공유하지 않는다.** 매 틱 새 `AttackInstanceId`/`ProcAttackScopeId` 및 대상별 새 `AttackId` 발급. t=1,2,...,30초에 순차적으로 30회 공격하고 마지막 틱 처리 후 종료한다.
- 상태: 장판 DA의 `OnHitEffects`에 `DA_WeaponEffect_ApplyBurning`을 연결한다. 장판 틱은 매번 해당 DA를 기반으로 `AreaTickAttackSpec.OnHitEffects`를 준비한다. **기존 `OnDamageApplied` 의미를 보존**하여 양수 HP 피해·대상 생존 조건에서 화상 **20%**를 매 대상·매 장판·매 틱 독립적으로 판정한다. **이미 화상 상태여도 추첨하고 성공 시 다시 적용**한다. 기존 화상 지속 시간을 `Now+Duration`으로 갱신하고 DoT 타이머와 다음 DoT 피해 시각은 그대로 유지하며, 동일 대상·상태에 별도 무한 인스턴스를 만들지 않는다. 이는 장판의 30% 생성 확률과 별개이며 **원래 무기의 장판 생성 효과는 다시 검사하지 않는다.**
- 종료: 30초 만료, 월드 전환/게임 종료 등에서 타이머·충돌·Loop FX·참조 정리. 무기 교체나 Pet Downed 이후에도 이미 생성된 장판은 원칙적으로 30초 유지(정책 변경 가능).
- 성능: Tick 함수 매 프레임 실행하지 않고 Timer 1초 사용. 장판 상한·대상 상한을 둔다. 장판 48개×대상 64명이라는 인위적 최악 상황에서는 초당 최대 3,072건의 유효 대상 처리 가능성을 검증한다.
- **확률 표기 주의:** 사용자가 이번 대화에서 예시로 말한 **화상 10%는 B무기의 기존 기획 20%를 변경하는 지시가 아니다**. B의 확정 입력값은 20%, 10%는 재추첨·갱신 규칙을 검증하기 위한 별도 테스트 데이터로 사용한다.

##### C. 처형

**목표:** HP가 얼마 남았는지와 무관하게 유효 대상의 사망을 확정한다. 무한 데미지(`MAX_FLT`)를 `TakeDamage`에 넣는 방식은 저항·오버플로·보상 귀속이 왜곡될 수 있다.

`TryExecute(Target, Context)` 같은 좁은 수신자 계약을 추가하여 일반 `HandleDeath` 절차(HP 0, 보상 한 번, 활성화 세대 갱신, 풀 반환)를 재사용한다. 현재 요구에 보스 면역은 없으므로 **기본 정책은 보스에도 적용**, 게임 밸런스상 면역이 필요하면 태그/DA에서 명시한다. 피해 0인 무효 명중·이미 죽은 적·풀 재사용 적에서는 발동하지 않는다.

##### D. 연쇄 공격

최초 명중 적을 `VisitedTargets`에 추가한다. 그 주변에서 다음 대상 1명 선택 → 새로운 Hit/AttackId로 피해 → 그 대상 기준 다음 1명을 검색하는 방식을 **2번** 반복한다. 점프 범위와 피해 감소는 DA 파라미터. 4/8 업그레이드는 DA의 `JumpCount` 또는 레벨별 수치로 바꾼다. 가장 가까운 대상 → 거리 동률 시 안정된 ID 순으로 선택하여 테스트 결과를 재현 가능하게 만든다. `Origin=EffectChild`인 각 연쇄 타격도 **공통 `HandleResolvedHit`**으로 처리하며, 각 타격의 `OnHitEffects`는 **연쇄 효과 DA의 `OnHitEffects`**에서 채운다. 이를 비워 두면 연쇄 타격마다 별도 효과 없이 종료한다.

##### E. Fire 패시브와 액티브 스킬 교체

E의 장착·시너지 조건과 스킬 슬롯 계약은 [P08 사례 E](#p08-사례-e)를 적용한다.

##### F. 회복 구슬

적중 시 20% 확률로 구슬 액터 생성. 구슬에는 `SourcePetInstanceId`, 픽업 가능 대상(`Ally`), 회복량 및 획득 유효성, 드롭 위치와 수명, 충돌·표시 FX를 넣는다. 접촉 시 `TryHeal()`을 호출하고 **실제 회복량이 성공적으로 반영된 경우에만** 구슬 소비·반환. 모든 Pet이 HP 최대인 경우의 미획득/만료 정책을 둔다. 현재 Pet은 Downed 시 별도 부활 규칙이 없으므로 기본적으로 구슬은 Downed를 즉시 부활시키지 않는다.

##### G. 구름 누적·젖음·번개

효과 10% 성공 시 대상(적 Actor + 활성화 세대)에 구름 스택 1을 등록한다. 스택은 기존 상태이상과 동일하게 **대상 컴포넌트**에서 관리하며, 1개 부착 Niagara로 높이·크기/농도를 시각화한다. `DA_Status_Wet`을 적용한다. 임계값은 기획 미확정이므로 예를 들어 `Threshold=3` 등 DA에서 정한다. 사용자 설명의 '일정 이상 쌓인 상태에서 효과가 적중'을 보존하려면 **이번 적중 전에 이미 임계값에 도달했는지** 검사하고, 초과 상태에서 새 10% proc 성공 시 강력한 낙뢰를 발동·스택 소비하도록 설계한다. 임계값 도달 즉시 발동과 구분한다. 공유 스택 기준(모든 Pet 공유 vs 소유 Pet별)도 DA/정책에서 결정한다. 기본 제안: `TargetGeneration + SourcePetInstanceId`로 분리한다.

낙뢰는 새로운 `AttackId`, 동일한 `RootAttackId`, `Origin=EffectChild`인 새 공격 스펙으로 한 번 적용한다. 설치 Pet의 **낙뢰용 속성 공격값**을 스냅샷으로 사용한다. 현재 Lightning 속성 보너스와 저항 처리가 완결되지 않아 `EPetStatType::LightningDamageBonus`, `ElementCombatComponent`·태그 처리를 함께 설계하거나 첫 테스트에서는 Normal 피해로 명시한다. 낙뢰의 `AttackSpec.OnHitEffects`는 낙뢰 효과 DA의 목록으로 채우고, 초기에는 **빈 배열**이므로 종료한다. 적이 풀에서 반환되면 스택과 부착 FX를 완전히 초기화한다.

##### H. 일반 몬스터/보스 피해 조정

`BeforeDamage`에서 대상의 **권위 있는 분류**(`Combat.Target.Normal`, `Combat.Target.Boss` 같은 태그 또는 Enemy DA 명시 enum)로 분기한다. 피해 계산은 `RawDamage × 3.0`(일반) / `RawDamage × 0.5`(보스)이며 **속성 저항이 적용되기 전에** 실행한다. 다른 데미지 배율과의 조합 순서, 치명타와의 관계를 명시해 동일 조건에서 항상 같은 결과가 나오도록 한다. 타깃의 이름 문자열/Actor 이름에 `Boss`가 포함됐는지로 판별하지 않는다.

---

#### 6. 리팩터링 범위 — 파일별 목적

##### 먼저 변경할 범위(P07 공통 기반)

| 상태 | 파일 | 목적 |
|---|---|---|
| MODIFY | `Data/PetWeaponItemDataAsset.h` | **`OnHitEffects[]` + `EventEffects[]`** 추가, `OnDamageStatusEffects` 이전 호환·마이그레이션 관리 |
| ADD | `Data/WeaponEffectTypes.h` | 공통 Trigger, ProcScope, **단일 `FWeaponEffectBinding`**, 검증·쿨다운·타깃 정책 |
| ADD | `Data/WeaponEffectDataAsset.h`(+필요 타입별 cpp) | 모든 효과가 사용하는 동일한 **`OnHitEffects[]`**. 기존 상태이상 DA는 말단 효과에서 참조 |
| MODIFY (필요한 범위만) | `Item/Weapon/BaseWeapon.{h,cpp}` | 장착 시 효과 준비·스냅샷 연동. **기존 `OnAttack`/공격 방식 오버라이드 유지**, 단일 `Attack()` 진입점 변경 강제 금지 |
| MODIFY | `Data/CombatDamageEvent.h`, `Data/CombatTypes.h` | RootAttackId, 개별 Hit ID, effect origin, **공통 `FCombatAttackSpec.OnHitEffects`**, 피해 결과 계약 |
| MODIFY | `Component/PetCombatComponent.{h,cpp}` | 무기 DA의 `OnHitEffects`를 **기본 공격 스펙으로 변환**, `EventEffects`의 비적중 트리거 연동. Pet AI의 호출 방식은 되도록 유지 |
| ADD | `Combat/CombatHitResolver.{h,cpp}` | **발사체·근접·Trace·폭발·장판의 공통 진입점**. 대상 적격성/세대·`BeforeDamage`·수신자 호출·결과 스냅샷·Executor 실행 순서 보장. **Actor/Subsystem 새로 만들 필요 없음** |
| MODIFY | `Item/Projectile/BaseProjectile.{h,cpp}` | 기존 직접 `TakeDamage` 경로를 **공통 Resolver 호출**로 단계적 치환, 탄 반환 이전 결과 스냅샷. 기존 풀링과 충돌 계약 보존 |
| MODIFY | `Character/Enemy/BaseEnemyCharacter.{h,cpp}` | **공격 정보 기반 실제 피해·처치 결과만** 확정. 무기 DA·`OnHitEffects` 순회 로직 추가하지 않음. 기존 보상·풀 경로 유지 |
| ADD | `Combat/WeaponEffectExecutor.{h,cpp}` | **현재 공격의 `OnHitEffects`만** 평가, 조건·확률·타깃 필터, 타입별 효과 실행, 비적중 `EventEffects` 디스패치, 순환 참조·예산 검사 |
| MODIFY | `Component/CombatStatusEffectComponent.{h,cpp}` | 기존 `TryApplyStatus` 진입점 유지, **활성 Burning 재적용 시 지속 시간만 갱신하고 DoT 주기 보존**, `Origin=AreaTick` 수용, 적용·갱신·거부 결과 구분 |
| ADD 또는 MODIFY | `Combat/RootAttackRuntimeState.{h,cpp}` 또는 기존 Executor 상태 저장 영역 | **`ProcAttackScopeId + EffectOwnerId + BindingId`** 기준 `PerAttack` 성공·실패 캐시. 멀티샷 공유·풀 반환 초기화 |
| ADD 또는 MODIFY | `Combat/WeaponEffectAssetPreloader.{h,cpp}`/기존 AssetManager·`EffectSubsystem` | 효과 참조 그래프 전체 DFS 검증, 비동기 프리로드, 하위 DA·Status·FX·Actor BP 클래스의 활성 Lease 관리 |
| ADD | `Combat/CombatCascadeBudget.h` 또는 동등 경량 구조 | **CascadeId별** 파생 깊이·Spec·피격 요청·AoE 대상 상한. 장판 전체 30초와 분리 |
| ADD 또는 MODIFY | Editor 데이터 검증 코드(`IsDataValid`·Validator) | `OnHitEffects`·`EventEffects` Trigger 범위, 순환 참조, 누락된 애셋, 범위·확률·단말 정책 검증. `AllowedWeaponTypes`는 **도입 안 함** |
| MODIFY | `Tests/PetStatusEffectTests.cpp` | 기존 상태이상 동작 유지 회귀 |
| ADD | `Tests/WeaponEffectTests.cpp` | 확률/동일 타입·동일 API/말단 종료/순환 거부/처치/교체 회귀 테스트 |

##### 사례를 구현할 때만 추가할 범위

| 관련 | 파일 / 에셋 후보 | 목적 |
|---|---|---|
| A | `DA_WeaponEffect_ExplosionLarge`, `DA_WeaponEffect_ApplyBurning`, FX/SFX | **Actor 없는** 순간 구형 범위 Overlap/필요 시 Trace·넉백·피격 요청. 폭발 공격의 `OnHitEffects`에 화상 적용. 전용 폭발 BP/Actor/풀 **생성하지 않음** |
| B | `Item/WeaponEffect/WeaponDamageAreaActor.{h,cpp}`, `BP_WeaponFireArea`, 장판 DA, FX/SFX, 활성 장판 등록부(기존 Subsystem 활용 가능) | **월드 Actor 필수**. 생성 1초 후 첫 공격·t=30초 마지막 공격, 독립 중첩, Pet·효과별 및 월드 총 개수 상한, **장판 틱의 화상 독립 추첨과 갱신**, 수명/풀/Lease 정리 |
| C | Enemy 또는 수신자 인터페이스 `TryExecute` | 체력과 무관한 사망 확정, 보상 1회 |
| D | 체인 TargetSelector와 `DA_WeaponEffect_Chain` | N단계 연쇄 피해, 대상 검색·점프 상한 |
| E | `Data/PetBaseDataAsset.h`, `Data/PetSynergyDataAsset.h`, `Component/PetItemComponent`, `Component/PetStatComponent` | 특화 속성 및 가역 Fire 보너스·Skill override 후보 |
| E/P08 | `Data/PetActiveSkillDataAsset.h`, `Component/PetCombatComponent`, `AI/Pet/BTService_PetActiveSkill` | AI 자동 스킬·활성 슬롯·쿨타임·취소·스킬 교체 |
| F | `Item/WeaponEffect/HealingOrbActor.{h,cpp}` | 아군 획득·회복·만료·풀 |
| G | 대상별 구름 상태 Component 또는 기존 상태 컴포넌트 확장 | 스택/부착 FX/낙뢰 발동/세대 정리 |
| H | `Data/DataTableRow/EnemyDataRow.h` 또는 적 분류 DA | Normal/Boss 범주를 명시적 데이터로 제공 |
| 공통 FX | `Subsystem/EffectSubsystem.{h,cpp}` | Attached·Loop·Stop cue 및 활성 사용자 수명 관리 |

기존 `UPrimaryDataAsset` 기반 `UPetItemDataAsset`을 유지하고, 초기에 생성하는 새로운 효과 정의는 공용 `UDataAsset` + 소프트 참조로 충분하다. 별도 독립 로드·식별이 필요해지는 시점에만 `UPrimaryDataAsset` 및 AssetManager scan 규칙을 추가한다. `BornToEndure.Build.cs`는 기존 `Engine`, `GameplayTags`, `Niagara`가 포함되어 있으며, 신규 모듈(`StructUtils` 등) 사용을 결정했을 때만 추가한다.

##### 기존 필드 마이그레이션 — 최종 실행 계획

**원칙:** 기존 P03/P05/P06이 완료된 `feat/pet-system` 기준으로 **작은 변경 → 검증 → 다음 변경** 순서다. `OnDamageStatusEffects`의 값을 소실하거나, 신규 `OnHitEffects`와 동시에 두 번 실행하지 않는다. 기존 `DT_WeaponItem`의 RowName·ItemID, `WeaponClass`, 발사체 풀/보상/Stat Source 계약은 보존한다.

###### A. 필드 1:1 이전 매핑

| 기존 필드/동작 | 새 위치 및 값 | 보존해야 할 의미 |
|---|---|---|
| `UPetWeaponItemDataAsset.OnDamageStatusEffects[i].Effect` | `WeaponDA.OnHitEffects[i].EffectDefinition → UStatusWeaponEffectDataAsset.StatusDA` | 기존 `DA_Status_*`를 재사용. 상태 스펙 정의를 복제하지 않음 |
| `OnDamageStatusEffects[i].Chance` | 새 `FWeaponEffectBinding.Chance` | 원래 0~1 수치 그대로 이전. **레거시에서는 `TryApplyStatus` 단독 추첨, 신규 공통 경로에서는 Executor 단독 추첨 후 `TryApplyStatus(Chance=1.0)` 호출**. 이중 추첨 금지 |
| 피해 후 살아 있는 적에게 상태 부착 | `Trigger=OnDamageApplied`, `ProcScope=PerHitTarget` | 기존 피해 양수 및 대상 활성 세대·생존 검사 |
| `UCombatStatusEffectDataAsset.EffectSpec` | 기존 그대로, **Burning의 재적용 계약만 명시적으로 확장** | 기존 상태이상 정의 재사용. 활성 Burning은 시간 갱신·기존 DoT 주기 유지·무제한 중첩 금지. 다른 상태이상 정책은 별도 결정 전 변경하지 않음 |
| `FCombatDamageContext.StatusEffects` | 호환용 입력으로 유지 → 명중 후 `AttackSpec.OnHitEffects`의 `ApplyStatus` 실행으로 이관 | 전환 도중 중복 적용 금지. DoT·보상 귀속 유지 |
| 새 무기 폭발 `EffectDefinition` | `UExplosionWeaponEffectDataAsset` | `RadiusCm`, `DamageScale`, 넉백 및 폭발 FX |
| 폭발 적중 시 추가 화상 | **폭발 DA의** `OnHitEffects` 안에 `DA_WeaponEffect_ApplyBurning` | 폭발 공격 스펙에 동일 타입으로 복사. 최초 무기 목록은 상속하지 않음 |
| B 장판 틱의 화상 | **장판 DA의** `OnHitEffects` | 틱마다 새 `ProcAttackScopeId`, 대상마다 `PerHitTarget` 화상 20% 추첨. 기존 화상도 `ExpireAt=Now+Duration`으로 재적용, DoT 주기 유지. 30% 장판 재생성 없음 |
| E의 상시 강화/조건부 스킬 | 무기 DA의 `EventEffects`: `OnEquip` / `OnSynergyChanged` | **파생 적중과 무관**한 영구/조건부 효과. 정의 DA·Binding 타입은 동일 |
| H의 피해 배율 | 무기 DA의 `EventEffects`: `BeforeDamage` | 피해 적용 전에 대상 분류로 배율 선택. 적중 후 효과 아님 |

###### B. 단계별 파일·에셋 변경, 검증과 복구

| 단계 | 변경 대상·목적 | 검증 게이트 | 실패 시 처리 |
|---|---|---|---|
| **M00 기준선** | 현행 `OnDamageStatusEffects` 값과 `DA_Status_*`, 5개 Weapon DA·DT Row, P03/P05/P06 테스트 결과 기록 | 각 무기 기존 상태이상 명중·확률·마지막 공격 ID·풀 정리 확인 | 코드·애셋 변경 없음 |
| **M01 계약 추가** | `WeaponEffectTypes.h`, `WeaponEffectDataAsset.h`, **무기·효과 DA 공통 `OnHitEffects`**, `EventEffects`, `FCombatAttackSpec`, `FCombatHitResolver` + Executor. **Trigger 검증·효과 그래프 전체 프리로드/Lease·Root Proc 런타임·Cascade 예산·피해 파이프라인** 추가. 기존 `OnAttack` 유지 | 다중 발사체 `PerAttack` 1회(실패 캐시 포함), 최초 폭발 동기 로드 0, 소프트 참조 순환 거부, Resolver 단일 호출, E/H 단계 확인 | 신규 Resolver/Executor 경로만 비활성화. 기존 직접 `TakeDamage` 유지 |
| **M02 상태이상 이전** | Fire/Ice/Water 등 기존 무기 DA의 상태 목록을 범용 효과 Binding으로 이전. 신규 경로는 Executor에서만 확률 추첨, Component에는 Chance=1.0 전달. **Burning 활성 재적용 갱신·DoT 주기 유지** 정책 추가 | 구·신 Chance 값·발동 분포·0%/100%·면역·생존·DoT·재적용 2회 성공·Pet/Enemy 회귀 확인 | 새 바인딩 해제 후 구 필드 단독 처리로 복귀 |
| **M03 파생 공격 효과 연결** | A의 **무Actor 폭발** DA `OnHitEffects` + 화상 DA, B의 **장판 Actor** DA `OnHitEffects` + 화상 20%. **장판 상한·독립 중첩·생성 후 1초 첫 공격·t=30 마지막 공격·틱별 독립 Proc**와 리소스·스냅샷·풀 수명 구현 | A 폭발 전용 Actor 생성 0·범위 대상마다 1회/화상. B는 0초 피해 없음·정상 상태 30회 틱·동일 적에 겹친 장판 각각 피해/화상 추첨·상한 초과 신규 장판 0·원본 무기 효과 재발동 0 | 해당 신규 효과 바인딩만 제거, 기존 피해 경로 유지 |
| **M04 레거시 제거·통합** | 모든 DA readback·UE-MCP 검사·PIE·자동화 통과 후 `OnDamageStatusEffects`의 입력과 호환 어댑터 제거. 기존 BP 참조/UAsset 직렬화 영향 선점검 | P01~P06·P07 회귀, 데이터 누락 0, Editor 재시작 시 로드 정상 | 이전 Git 버전의 소스·에셋 복구 후 다시 검증 |

**이중 적용 방지 규칙:** M01~M03에서는 `ResolveEffectiveOnHitEffects`가 신규 `OnHitEffects`와 기존 필드를 읽되 동일 이전 항목은 **한 경로에서 한 번만** 실행한다. 새 상태이상 바인딩이 존재하면 그것이 우선이며, 아직 이전하지 않은 레거시 항목은 누락하지 않고 호환 어댑터가 처리한다. **특히 `BuildAttackInfo`는 같은 상태이상을 기존 `DamageContext.StatusEffects`와 새 `AttackSpec.OnHitEffects` 양쪽에 동시에 넣지 않는다.** 레거시 경로가 선택되면 기존 `TakeDamage`와 `TryApplyStatus(Chance=구형 값)`가 처리하고 Executor는 건너뛴다. 신규 경로가 선택되면 해당 `StatusEffects` 주입을 생략하고 **Executor가 Binding.Chance를 추첨한 뒤 성공 시 `TryApplyStatus(Chance=1.0)`을 한 번 요청**한다. 제거는 M04 승인 이후에만 한다. 실제 성공 횟수는 시뮬레이션·시드 고정 테스트로 검증한다.

**데이터 갱신 대상:** 기존 `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_{Fire,Lightning,Wind,Water,Ice}_01`의 실제 참조/필드 값을 우선 조회한다. P05에서 연결된 `/Game/Data/Status/DA_Status_{Burning,Poisoned,Wet,Frostbite,Bleeding,Plague}` 등 기존 애셋은 이름/타입을 보존한다. 신규 효과 DA 이름은 **제안 이름**이며, 실제 생성 전 UE-MCP에서 동일 경로 중복·부모 클래스·필드 계약을 검증해야 한다.

**데이터 검증 실패의 기준:** 잘못된 `Chance`(0~1 범위 외), 누락된 효과 DA/StatusDA, 자기 자신 또는 상위 효과 DA를 다시 참조하는 순환, `OnHitEffects`에서 금지된 Trigger 또는 `EventEffects`에서 금지된 Trigger, **새 적중을 만들지 않는 효과의 불필요한 `OnHitEffects` 설정**, 준비되지 않은 ActorClass/FX, 복수 동일 BindingId, 장판의 0 이하 주기·시간/개수 제한 오류, 효과별 핵심 설정치 누락 등은 검증·테스트에서 실패시킨다. 유효한 **다른 부모가 같은 화상 DA를 공유**하는 것은 허용한다. **AoE에 대한 공격 방식별 호환성/중복 발동 정책 검사(개선안 6)는 추가하지 않는다.**

**리팩터링 범위 제약:** M00~M03 작업에서 기존 `DA_Status_*` 삭제, `DT_WeaponItem` RowName 재명명, 기존 Pet/무기 BP 삭제, `ABaseWeapon::Attack()` 단일 진입점 강제 도입, `ObjectPoolSubsystem`의 등록·해제 계약 무단 변경은 수행하지 않는다. **`BaseProjectile`의 Resolver 전환 시 기존 `TakeDamage`를 별도로 재호출하여 두 번 피해를 주지 않도록 한다.** 데이터 이전 후 변경 목록·필드별 이전값·검증 결과를 표로 기록해 최종 승인 후 M04를 수행한다.

---

#### 7. 검증 전략: Automation + PetTest ImGui

| 검증 묶음 | 유형 | 통과 조건 |
|---|---|---|
| 레거시 회귀 | Automation `BornToEndure.Pet.StatusEffects`, Damage, Synergy | P03/P05/P06 기존 자동화 결과 유지, 기본 무기 빈 효과일 때 기존 피해/보상 동일 |
| **기존 무기 호출 계약** | Automation/정적 리뷰 | `ABaseWeapon::OnAttack(FPetAttackInfo, TargetLocation)` 호출 및 `AFireWeapon` 오버라이드 유지. **새 단일 `Attack()` API 도입을 강제하지 않음** |
| **공통 피격 Resolver** | Automation | Projectile 경로와 모의 Sweep·Trace·Area 요청이 **동일 `ResolveHit`**에 들어가고, 수신자 **피해 결과 확정 → Executor 실행** 순서 보장 |
| **수신자 책임 격리** | Automation/정적 리뷰 | `ABaseEnemyCharacter`에는 효과 DA 순회/확률 추첨/새 폭발 Spawn 로직 0. Resolver·Executor만 `OnHitEffects` 평가. 기존 HP/저항/보상 값 동일 |
| **중복 피격 방지** | Automation | 기존 직접 `TakeDamage`와 Resolver 경로가 동시에 호출되어 **2배 피해가 발생하지 않음**. 사망·풀 반환 전에 HitResult 확정, 동일 `AttackId`의 중복 피해 0 |
| 확률 | Automation, `FRandomStream` 고정 seed | 0%는 절대 0회, 100%는 모두, 0.5/10/20/30%는 반복 표본의 통계적 허용 범위. **상태이상 확률의 이중 추첨 없음** |
| A | Functional + ImGui `ForceProc` | 한 발 명중에 폭발 최대 1회, 1000cm 안 유효 적당 피해 1회, 밀어내기, 아군 0. **폭발 게임플레이 Actor Spawn 0**, Niagara/Sound 1회, 폭발 피격 적마다 화상 1회 평가, 원본 무기 폭발 재발동 0 |
| B | Functional + 시간 제어 | **장판 `AWeaponDamageAreaActor` Spawn/풀 획득 1회**, t=0 피해 0, t=1 첫 타격, 정상 조건 t=1..30 총 30회, 틱마다 **독립 20% 화상 재추첨**, 기존 화상 재적용 성공 시 만료 시각 갱신/DoT 주기 유지, 틱마다 장판 신규 생성 0, 만료 후 0회 |
| 계층/종료 | Automation + 에셋 검증 | A → 폭발 → 화상 → 종료, **`OnHitEffects` 빈 DA**는 새 효과 0회, A → B → A 순환 참조 거부, 여러 부모의 공유 화상 DA 허용 |
| **동일 데이터·실행기** | **Automation** | 무기 DA/폭발 DA/장판 DA 모두 `TArray<FWeaponEffectBinding> OnHitEffects`를 사용; 최초/파생 공격에서 **같은 `HandleResolvedHit` 함수 호출**, Root/Child 타입 분기 0 |
| 공격 스펙 격리 | Automation | `RootAttackId` 유지, 적마다 다른 `AttackId`, 파생 `AttackSpec.OnHitEffects`에 **원본 무기 목록 자동 복사 0**. 첫 명중과 폭발 명중의 EffectId 로그로 검증 |
| 효과 종료/무피해 | Automation | 빈 목록 즉시 종료, 화상 적용 후 새 적중 미생성, `OnDamageApplied`는 피해 0일 때 미실행, `OnHitConfirmed`는 정책에 따라 피해 0에도 가능 |
| **공격 정보 보존** | Automation | 발사체/폭발/장판/DoT 모두 출처·RootAttackId·공격 스탯·현재 `OnHitEffects` 설정 보존. 자식은 원본 무기 목록 미상속. 무기 교체 이후도 유효한 스냅샷과 참조 수명 유지 |
| **아군 수신자** | Automation/Functional | 아군 회복·버프 대상에도 공통 AttackSpec/Request 사용. 음수 피해 적용 없음. `AppliedHealing`·`bBuffApplied` 결과 구분 |
| C | Automation + Functional | HP 최대·낮음 상관없이 유효 적 사망, 중복 보상 0, 대상 재사용 시 이전 지시 무시 |
| D | Automation | 2/4/8회 점프, 기존 대상 재방문 0, 아군 0, 추가 proc 0, 거리·대상 부족 시 정상 종료 |
| E | Automation + PIE | 장착/해제 Fire 보너스 원복, Fire 4→5→4와 Fire 특화 비교, 기존 쿨타임 보존·캐스팅 스냅샷 |
| F | Functional | 유효 아군만 구슬 획득, HP 최대 초과 0, Downed 정책 준수, 만료 후 Actor/FX 회수 |
| G | Functional | 세대별 스택 정리, 젖음 적용, 임계치 이상에서 신규 성공 시 낙뢰, 재활성된 적에 구름 잔류 0 |
| H | Automation | Normal 3.0배 / Boss 0.5배 **저항 적용 전** 검증, 기타 대상 fallback 정책 검증 |
| 장판 독립성·상한 | Automation + Functional + ImGui | 동일 적에 겹친 장판 3개면 틱마다 각 1회 독립 피해·각 1회 독립 화상 추첨, 다른 장판의 캐시를 재사용하지 않음. Pet·효과별 3개/전체 48개 잠정 상한 초과 생성 거부. 기존 장판 조기 회수 없음 |
| 상태이상 재적용 | Automation + 시간 제어 | 활성 Burning도 매번 추첨. 성공 시 `ExpireAt=Now+Duration`, 동일 대상의 Burning 상태 인스턴스 수 1개, `NextDotTickAt` 불변, 출처 갱신 정책 준수. 실패 시 만료 시각·타이머 변화 0 |
| 전체 참조 그래프 | Editor Validation + Functional | 공유 말단 허용, 참조 순환 거부, 미로드 하위 DA/FX/ActorClass 최초 발동 동기 로드 0, 장착 해제 후 살아 있는 장판 Lease 유지 |
| Spec·Proc·예산 | Automation | 대상당 Spec `TArray` 복사 0, 멀티샷 `PerAttack` 성공/실패 공통 캐시, 장판 틱별 별도 `ProcAttackScopeId`, `CascadeId`별 예산 소진 시 추가 파생만 거부 |
| 수명·성능 | PIE + Unreal Insights | 무기 교체 중 비행탄·장판의 **하위 효과까지** 정상 동작, Asset 임대 균형, 루프 FX 종료, 장판 48개×대상 64명 최악 fixture 관찰 후 상한 조정 |

ImGui는 `PetTest`에서 다음을 보여주면 좋다: `Pet/Weapon InstanceId`, `RootAttackId`, **현재 공격의 `OnHitEffects` 항목 수/EffectId·공격 Origin·생성 출처 EffectId**, 현재 확률·쿨타임, 최근 20개 `HitResult`, 강제 발동 on/off, 생성 장판/구름 스택, 현재 프레임 추가 피해 횟수. `Root/Child`라는 서로 다른 효과 배열·실행 경로를 디버거에 노출하지 않는다. ForceProc는 **개발 테스트 빌드에서만** 허용한다.

#### 8. 구현 순서(한 번에 최대 3개)

1. **지금: M00~M02 — 데이터·기반 마이그레이션** — 기존 `OnAttack` 유지, `OnDamageStatusEffects` 호환 보존, 무기·효과 DA 공통 **`OnHitEffects`** 및 `EventEffects` 정의, **`FCombatAttackSpec` → 공통 `FCombatHitResolver` → 수신자 → `UWeaponEffectExecutor`** 계약 구현·검증. 기존 P05 피해·상태이상 결과 유지.
2. **다음: M03 — A·B 실전 사례** — **Actor 없는 A 폭발**의 `폭발 → 화상 → 종료`를 100% 강제 발동 fixture로 검증. **Actor 기반 B 장판**의 최대 개수·독립 중첩·첫 틱 t=1초·최종 틱 t=30초·매 틱 20% 새 추첨·기존 화상 지속 시간 갱신/DoT 주기 유지·FX Lease·무기 교체 후 스냅샷 유지 검증.
3. **후속: M04 및 P07-D·H→P08-E** — 새 경로 검증 후 레거시 필드 제거. 범용 타깃 선택·PreDamage 수정과 Fire 5/특화 Fire/패시브·스킬 교체 통합. F/G/C는 개별 정책·에셋 확정 후 Action으로 증설.

**구현 승인 전에 확정할 디자인 변수:** A/B의 '크기'가 반경인지 지름인지, **A 폭발 하위 화상 확률(20%는 설명용 예시)**, A/B/D/G의 기본 피해 계수와 타깃 한도, **장판 상한 제안값 3/48과 성능 목표**, C의 보스 면역 여부(현 요구는 기본 허용), G 구름 누적 기준 및 스택 소유, E의 `+30%`가 **보너스 30%p**인지 **최종 피해 ×1.3**인지, F 회복 구슬의 획득 대상·Downed 정책. **B의 최초 공격 시각·매 틱 재추첨·활성 화상 지속 시간 갱신·DoT 타이머 유지 및 독립 장판 피해는 확정되었으므로 미정 항목에 다시 넣지 않는다.**

---

#### 9. 설계 근거·출처

- 프로젝트: [BornToEndure](https://github.com/toproof25/BornToEndure/tree/feat/pet-system), [PetSystemRework.md](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Docs/Plans/PetSystemRework.md)
- 핵심 기존 코드: [PetWeaponItemDataAsset.h](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Source/BornToEndure/Data/PetWeaponItemDataAsset.h), [PetCombatComponent.cpp](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Source/BornToEndure/Component/PetCombatComponent.cpp), [BaseProjectile.cpp](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Source/BornToEndure/Item/Projectile/BaseProjectile.cpp), [BaseEnemyCharacter.cpp](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp), [CombatStatusEffectComponent.cpp](https://github.com/toproof25/BornToEndure/blob/feat/pet-system/Source/BornToEndure/Component/CombatStatusEffectComponent.cpp)
- Epic 공식: [Data Assets](https://dev.epicgames.com/documentation/en-us/unreal-engine/data-assets-in-unreal-engine), [Asset Management](https://dev.epicgames.com/documentation/unreal-engine/asset-management-in-unreal-engine), [Referencing Assets](https://dev.epicgames.com/documentation/en-us/unreal-engine/referencing-assets-in-unreal-engine), [Gameplay Timers](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-timers-in-unreal-engine), [Damage API](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UGameplayStatics/ApplyRadialDamage?application_version=5.8)

---

#### 10. Mermaid — A무기: 같은 `OnHitEffects` 검사 → 폭발 → 화상 → 종료

```mermaid
flowchart TD
    A["무기 DA: OnHitEffects = 폭발 10%"] --> B["PetCombat: 기본 공격 스펙 생성"]
    B --> C["AttackSpec.OnHitEffects = 무기 DA 목록"]
    C --> D["AFireWeapon 발사 → 충돌 → 공통 Resolver → HitResult"]
    D --> E{"현재 공격의 OnHitEffects 존재?"}
    E -- "없음" --> Z["종료"]
    E -- "있음" --> F{"폭발 10%·실피해 조건 충족?"}
    F -- "실패" --> Z
    F -- "성공" --> G["Actor 없이 반경 1000cm 조회·FX/SFX 1회"]
    G --> H["폭발 DA: OnHitEffects = 화상"]
    H --> I["ExplosionAttackSpec.OnHitEffects 설정"]
    I --> J["대상별 새 AttackId·HitRequest → 공통 Resolver"]
    J --> K["폭발 피해·넉백·HitResult → 같은 Executor"]
    K --> L{"폭발 피해 양수·대상 생존?"}
    L -- "아니요" --> Z
    L -- "예" --> M["화상 확률 1회·TryApplyStatus"]
    M --> N["화상 DA: 새 적중 없음"]
    N --> Z
```

> 최초 발사체와 폭발은 **동일한 `FCombatAttackSpec` 구조·동일한 `FCombatHitResolver`·동일한 `HandleResolvedHit`**를 사용한다. 각 공격 스펙 안의 `OnHitEffects` 데이터만 다르다. **폭발 전용 `AActor`는 생성하지 않는다.** 폭발 DA의 화상 확률은 게임 디자인에서 미확정이다(설명용 예시 20%). 폭발 FX/SFX는 **대상마다 반복 생성하지 않고 폭발 1회당 한 번** 재생한다.

#### 11. Mermaid — E무기 장착·시너지·스킬 변경

E의 흐름도는 [P08 사례 E](#p08-사례-e)에 둔다.

#### 12. [필수 개선안 1·4] 효과 참조 그래프 검증·사전 로드·에셋 수명

##### 12.1 설계 의도와 완료 조건

**문제:** `TSoftObjectPtr<UWeaponEffectDataAsset>`는 약한 경로 참조다. 무기 DA가 메모리에 로드되었다는 사실만으로 `폭발 DA → 화상 효과 DA → 상태이상 DA → FX/SFX` 전체가 로드되어 있다고 보장할 수 없다. 특히 최초 명중 순간 `LoadSynchronous()`를 호출하면 게임 스레드 지연이 발생할 수 있다. 무기 교체 이후 남은 장판의 소프트 참조 수명도 별도로 해결해야 한다.

**완료 계약:** 무기 장착 **준비 단계**에서 그 무기가 접근할 수 있는 모든 효과 정의·필수 런타임 리소스의 **추이적 참조 폐포(transitive closure)**를 검증하고 비동기 로드한다. 로딩 완료·검증 성공 시에만 새 무기를 `Ready`로 확정한다. 진행 중인 발사체·폭발 작업·장판이 소비하는 애셋은 마지막 소비자가 종료될 때까지 상주한다. 피격 콜백에서 동기 로드하지 않는다.

##### 12.2 그래프 정의와 순환 검증

- 노드: `UWeaponEffectDataAsset` 인스턴스. 진입점: `WeaponDA.OnHitEffects[]`, `WeaponDA.EventEffects[]`.
- 간선: 각 Binding의 `EffectDefinition`, 각 효과 DA의 **동일한 `OnHitEffects[]`**. 타입이 다른 하위 효과 배열을 만들지 않는다.
- 리프의 부가 리소스: `StatusDA`, Niagara, Sound, 배우 클래스/Blueprint 클래스, Curve·Material 등 해당 효과 실행에 실제 필요한 소프트 경로.
- DFS 색상: `Unvisited → Visiting → Visited`. `Visiting` 노드를 다시 만나면 **순환**이다. `Visited` 노드를 공유 참조하는 것은 정상이며 허용한다.
- `Weapon A → Explosion → Burning`은 적합. `Explosion → Explosion`과 `Explosion → Chain → Explosion`은 거부. `Weapon A → Burning`과 `Weapon B → Burning` 공유는 허용.
- 직접 참조뿐 아니라 **전체 그래프**에서 누락된 경로, 잘못된 클래스 타입, 필요한 리소스 미설정, 참조 깊이·전체 노드 수의 비정상 폭증을 검사한다.
- Terminal 효과(`ApplyStatus`, 스탯 보너스, 단순 회복 등) DA에 `OnHitEffects`가 설정되면 **그 효과가 새 피격을 발생시키지 않으므로** 오류로 취급한다.
- `OnHitEffects` 항목의 허용 Trigger: `OnHitConfirmed`, `OnDamageApplied`, `OnKill`. `EventEffects`의 허용 Trigger: `OnEquip`, `OnUnequip`, `OnAttackCommitted`, `OnSynergyChanged`, `BeforeDamage`. **같은 Binding 타입을 사용하지만 위치별 유효성 규칙은 다르다.**
- **이번 버전에 추가하지 않는 검증:** `AllowedWeaponTypes`, 무기 방식별 폭발 호환성, AoE의 공격당 발동 횟수 강제 제한. 이 검증은 개선안 6의 범위로 보류한다.

UE5.8 구현에서는 `IsDataValid(FDataValidationContext&)`에 객체 자체의 기본 검증을 둘 수 있고, 여러 DA를 횡단해야 하는 그래프 검증은 Editor Validator 또는 검증 서비스에 구현해 데이터 검증/Automation에서 재사용할 수 있다. 에셋이 디스크에 있지만 메모리에 없는 경우의 경로·Asset Registry 조회/로드 정책은 에디터와 런타임을 구분한다.

##### 12.3 비동기 프리로드의 범위

1. 장착할 Weapon DA와 공격 방식별 필수 클래스를 확인한다.
2. 무기 `OnHitEffects`·`EventEffects`에서 시작해 모든 하위 Effect DA 경로를 수집한다.
3. 각 효과 실행에 필요한 `StatusDA`·Niagara·Sound·Actor Class 등의 경로를 수집한다.
4. 경로 중복을 제거한 뒤 하나의 준비 작업으로 비동기 로드한다. 필요하면 `UAssetManager`와 `FStreamableHandle`을 사용하며, `UPrimaryDataAsset`/Asset Bundle을 쓰는 경우 **명시적으로 Bundle에 포함된 참조만** 자동 확장된다고 가정한다.
5. 완료 콜백에서 모든 필수 결과의 타입·유효성·하위 참조 해소를 재확인한다.
6. 실패 시 새 장착 완료를 알리지 않는다. 이미 장착된 이전 무기가 있다면 그 상태를 유지하는 쪽을 권장한다.
7. 성공 시 준비 결과의 리소스 소유권을 장착 무기 및 시작되는 공격의 Asset Lease로 연결한다.

**중요:** 부착 시 한 번만 로드하고 이후 언젠가 알아서 살아 있기를 기대해서는 안 된다. Actor의 `UPROPERTY()`로 추적되는 `TObjectPtr<UObject>`/`TSubclassOf` 등과 관리자의 강한 참조, 아직 유효한 스트리머 Handle을 상황에 맞게 사용한다. 단순 C++의 GC 비추적 `UObject*`, 로드가 완료됐지만 더는 보유하지 않는 임시 Handle, `TSoftObjectPtr`만으로는 공격 수명 전체를 보장할 수 없다. `FCombatAttackSpec`을 USTRUCT로 선언하더라도 **그 인스턴스가 `UPROPERTY` 경로를 통해 실제로 GC에 도달하는지** 확인한다.

##### 12.4 Lease의 보유·해제 시점

| 소비자 | Lease 획득 | Lease 해제 |
|---|---|---|
| 장착된 무기 | 장착 준비 완료 | 장착 해제 후 자신의 진행 중 공격에 양도·공유한 참조까지 정리된 시점 |
| 발사체 | 공격 Spec 설정/풀 획득 및 활성화 | 충돌 처리·연쇄 생성 완료 후 풀 반환 시 |
| 순간 폭발 | 실행을 시작할 때 상위 공격 Lease 공유 | 모든 대상의 Resolver·Executor 처리 및 FX 생성 요청 완료 후 |
| B 장판 | Actor 생성 또는 풀 활성화 시 **자체 Lease 보유** | 30번째 공격/월드 정리로 종료하고 루프 FX 중지 후 반환 시 |
| 회복 구슬 | Actor 생성 시 | 획득·만료·월드 정리 시 |
| 부착·반복 FX | EffectSubsystem의 FX 핸들 생성 시 | 해당 FX 종료 콜백 또는 명시적 Stop 후 |

장판이 살아 있는 동안 Weapon Actor가 사라져도 사용 가능한 스냅샷과 하위 효과가 유지되어야 한다. *생성한 무기가 소유자이기 때문에 모든 자원을 소유한다*는 관계를 만들지 않는다. FX를 실제로 더 오래 재생하는 경우에는 장판 게임플레이 종료와 FX 수명의 선후관계도 명시한다.

##### 12.5 실패·취소·동시 요청

- 장착 준비 중 무기를 다시 변경했다면, 이전 비동기 완료 콜백은 **요청 세대(RequestGeneration)**와 장착 대상 ID를 대조한 뒤 무시·Lease 정리한다.
- 로드 대상 일부가 실패했다면 전투 도중 해당 효과만 늦게 로드하는 대신 장착 준비 실패(또는 명시적으로 정의한 안전한 비활성화)로 처리한다. 기본값은 **준비 실패**다.
- 월드 종료/PIE 중단/레벨 전환 시 로드 요청과 장판·발사체 활성 이용자를 정리한다. `EndPlay`와 풀 반환이 모두 호출되어도 Lease를 이중 해제하지 않도록 한다.
- 개발·테스트용 로그에는 Weapon Asset ID, 실패 Asset Path, DFS 간선, 준비 시간, 활성 Lease 수를 남긴다.

**검증 Gate:** `A→Explosion→Burning→FX` 최초 발동에서 게임플레이 동기 로드 0, 에셋 경로 실패/순환 검출, 장착 교체 후 기존 B 장판의 하위 화상·연출 정상, 반환 후 활성 Lease 누수 0.

---

#### 13. [필수 개선안 2 · 개선안 3의 최소 변경] 공격 데이터·확률 상태·복사·풀링

##### 13.1 불변 정의/스냅샷/가변 상태의 세 층

| 층 | 예 | 변경 가능성 | 소유자 |
|---|---|---|---|
| 콘텐츠 정의 | Weapon DA, Effect DA, Status DA, Niagara/SFX 설정 | 런타임에 읽기 전용 | 준비된 애셋과 Asset Lease |
| 공격 스냅샷 | `FCombatAttackSpec`, 공격 시 수치, 현재 `OnHitEffects` Binding 집합 | 생성 후 불변으로 취급 | 발사체/범위 실행 컨텍스트/장판 틱 |
| **공격 가변 상태** | PerAttack 시도 여부·성공 여부, 캐시·Cascade 카운터 | 공격 실행 중 변경 | **공유 `FRootAttackRuntimeState`와 Cascade 컨텍스트** |
| 대상 가변 상태 | HP, `Burning` 종료 시각·다음 DoT 피해 시각 | 피격/상태 적용 중 변경 | 대상의 Combat/Status Component |
| 장판 가변 상태 | Timer, TickIndex, `AreaInstanceId`, 활성 슬롯 | 장판 수명 동안 변경 | 장판 Actor + 활성 장판 등록부 |

절대 금지: `UWeaponEffectDataAsset`에 `bProcRolled` 같은 실행별 가변 값 저장, `FCombatAttackSpec`의 효과 배열 안에서 대상별 추첨 결과 수정, 풀 반환 시 기존 발사체의 Proc 상태 재사용.

##### 13.2 논리 식별자와 정확한 공유 경계

| 필드 | 기본 공격 1회 | A 폭발 | B 장판의 첫 틱 | B 장판의 다음 틱 |
|---|---|---|---|---|
| `RootAttackId` | 새 GUID R | R 보존 | 최초 B 공격의 R 보존 | R 보존 |
| `AttackInstanceId` | 새 GUID P | 새 GUID X | 새 GUID T1 | 새 GUID T2 |
| `ProcAttackScopeId` | R | 이 효과의 즉시 파생 정책에 따라 R 또는 새 Scope | **새 GUID S1** | **새 GUID S2** |
| `CascadeId` | 새 GUID C0 | 직접 파생이면 C0 | **새 GUID C1** | **새 GUID C2** |
| `AreaInstanceId` | 없음 | 없음 | 동일 A | 동일 A |
| `AreaTickIndex` | 없음 | 없음 | 1 | 2 |
| `AttackId` | **대상별 새 GUID** | 대상별 새 GUID | 대상별 새 GUID | 대상별 새 GUID |

**강한 규칙:** 최초 다중 발사체가 같은 무기 공격에서 생성되면 `ProcAttackScopeId=RootAttackId`를 공유한다. 장판의 화상처럼 매 초 새로운 공격을 하는 실행체는 **틱마다 새 `ProcAttackScopeId`**를 발급한다. `RootAttackId`는 기원/통계/디버깅을 위해 유지되며 30초 전체를 하나의 `PerAttack` 추첨으로 묶는 용도로 사용하지 않는다.

##### 13.3 `PerAttack` 상태 저장

- **키:** `(ProcAttackScopeId, EffectOwnerId, BindingId)`. `EffectOwnerId`는 무기/효과 Binding 목록의 소유자 식별자이고, `BindingId`는 목록 내 안정적인 항목 ID다. 표시용 효과 이름이나 `EffectDA` 포인터만으로 키를 구성하지 않는다.
- **값:** `bAttempted`, `bSucceeded`(최초 시도에서 실패한 경우도 기록). 쿨다운형 효과는 이 캐시와 별개로 **Pet/장착 무기 인스턴스 런타임**에서 시간·SourceId를 관리한다.
- **소유:** 같은 공격 루트의 발사체들이 공유하는 짧은 수명 `FRootAttackRuntimeState`. `TSharedPtr` 기반 순수 C++ 컨텍스트 또는 Executor의 안전하게 정리되는 Scope 맵 중 현행 구조에 맞는 하나를 사용한다.
- **수명:** 마지막 직접 발사체/즉시 파생 실행이 끝나면 해제한다. 생성된 **30초 장판이 과거의 Root Proc 맵까지 붙잡을 필요는 없다**. 장판은 필요한 **불변 계보 정보와 장판 자체 Lease만 유지**하고 틱마다 새로운 확률 Scope를 만든다.
- **풀 반환:** `AttackSpec`, 공유 상태 참조, 이전 TargetRef, Effect/FX 핸들, 타이머, 세대·Activation ID를 초기화한다. 이전 활성화 세대의 지연 충돌/Timer 콜백은 무시한다.

##### 13.4 확률 소유권의 최종 계약

> **신규 `OnHitEffects` 경로에서는 각 `FWeaponEffectBinding.Chance`를 `UWeaponEffectExecutor`가 한 번 추첨한다. 성공하면 Action을 실행한다. `ApplyStatus` Action은 `TryApplyStatus`에 Chance=1.0으로 전달한다.**

실행 순서: `Trigger` 유효성 → 대상 세대/상태·Cooldown 등 조건 → ProcScope 캐시 확인 → RNG 판정 및 캐시 기록 → Action 실행. 조건을 만족하지 않아 아직 유효한 Proc 평가가 시작되지 않은 경우에는 `PerAttack`의 시도 횟수를 소비하지 않는 것으로 정의한다. 조건을 만족한 최초 추첨에서는 실패해도 소비한다. 한 바인딩의 RNG 실패가 다른 바인딩 추첨을 막지 않는다.

레거시 `OnDamageStatusEffects` 경로에는 기존 컴포넌트 추첨을 유지하다가, 해당 바인딩을 신규 경로로 이전한 순간부터 새 계약으로 바꾼다. **한 상태이상 발동에 확률을 두 번 적용하는 과도기는 허용하지 않는다.**

**B 특수성:** 각 장판의 매 틱에서 각 대상에게 `PerHitTarget` 발동 기회를 독립적으로 생성한다. 다른 장판·다른 틱·이미 활성 상태이상 여부가 RNG 캐시 키를 공유하지 않는다. 기존 화상 여부는 **확률 적용 후 상태이상 적용/갱신 단계**에서만 사용한다.

##### 13.5 `FCombatAttackSpec` 복사 비용 제한

- 처음 무기 공격을 만들 때만 무기 DA의 Binding을 **당시 확정 수치로 스냅샷**한다.
- 폭발이 발생하면 폭발 DA의 `OnHitEffects`로 **폭발 공격 Spec 하나**를 구성한다. 대상 N명에게는 `ResolveHit(Request, const AttackSpec&)` 방식으로 전달한다. 각 대상마다 `TArray`를 복사하지 않는다.
- 장판은 생성 시점에 **Pet 피해·효과 정의의 불변 기반 스냅샷**을 만든다. 매 틱 새로운 공격 Spec을 한 번 구성하고 대상들에게 참조로 공유한다.
- Spec은 **읽기 전용 입력**이다. 대상별 HitRequest/HitResult는 경량 구조체로 따로 생성한다.
- **지금 하지 않음:** 모든 Spec을 POD화, `OnHitEffects`/`BeforeDamageEffects` 배열을 무조건 DA 포인터만으로 대체, 공유 스냅샷/아레나 풀을 성능 측정 전에 도입.
- 향후 실제 `TArray` 복사가 병목일 때 `TSharedRef<const FResolvedEffectBindingSet>` 같은 C++ 읽기 전용 집합 공유를 검토할 수 있다. 이때 UObject 수명은 별도 `UPROPERTY`/Lease가 보장해야 한다. **`TSharedPtr` 자체는 UObject GC 소유권을 자동 제공하지 않는다.**

##### 13.6 정확성 테스트

1. 루트 공격 하나가 세 발사체로 퍼져 모두 적중해도 A의 `PerAttack 10%`는 한 번만 추첨한다. 실패 결과 역시 공유된다.
2. 같은 소프트 참조 효과 DA를 다른 Binding 두 개가 사용하더라도 서로 다른 `BindingId`면 각각 계산된다.
3. B 장판 3개가 동일 적을 같은 초에 때리면 **RNG 시도 3회**, 해당 적에 대한 **피격 3회**가 발생한다.
4. 같은 장판이 1초와 2초에 적중하면 추첨 Scope가 달라지며, 첫 시도의 성공/실패가 두 번째 시도에 영향을 주지 않는다.
5. 발사체·장판 풀 재활성화 시 이전 캐시·스냅샷·FX·세대가 잔류하지 않는다.
6. 폭발의 대상 수를 1→64로 변경해도 **폭발 Spec 효과 배열 값 복사 횟수는 대상 수에 비례해서 증가하지 않는다.**

---

#### 14. [확정 개선안 8] B무기 장판 완성 동작 명세

##### 14.1 콘텐츠 수치·정책 및 확정 수준

| 속성 | 최종 문서 값 | 상태·의미 |
|---|---|---|
| 최초 장판 생성 | `OnDamageApplied`, 확률 **30%** | **[기존 확정]** 장판 슬롯이 존재하는 적중에서 유효 발동 평가 |
| 반경 | **500cm** | **[기존 잠정 해석]** 사용자의 '500 크기'를 반경으로 읽음. 지름 여부 확인 필요 |
| 지속 시간 | **30초** | **[확정]** 정상 조건에서 공격 시도 30회 |
| 최초 피해 시각 | **생성 후 1초** | **[확정]** `t=0` 피해 0 |
| 주기 | **1초** | **[확정]** t=1..30초의 주기 공격 |
| 장판 간 중첩 | **독립 피해·독립 화상 RNG** | **[확정]** 병합·교체·중복 상쇄 없음 |
| 매 틱 화상 확률 | **20%** | **[기존 확정]** 원래 B무기 예제. 사용자의 최근 10%는 동작 설명용 가정 |
| 활성 Burning 대상 | 화상 20%를 **매번 새로 추첨** | **[확정]** 활성 상태이상 존재를 확률 필터로 쓰지 않음 |
| 화상 재적용 | 만료 시각 `Now+Duration` 갱신 | **[사용자 확정]** 별도 독립 인스턴스 무한 생성 금지 |
| DoT 주기 | 기존 `NextDotTickAt` 및 Timer 유지 | **[권장 구현 계약]** 재적용 직후 일정 지연/가속/추가 DoT 틱 없음 |
| 같은 상태 인스턴스 | 대상+상태 태그 기준 1개 | **[권장 구현 계약]** 다른 Pet의 재적용도 같은 상태를 갱신; 피해 출처 귀속 §14.5 |
| 동일 Pet·동일 효과 장판 상한 | **3개** | **[권장 초기값]** 콘텐츠·성능 측정으로 조절 |
| 월드 전체 장판 상한 | **48개** | **[권장 초기값]** 전체 피해 장판 등록부 기준 |
| 장판당 틱 처리 대상 상한 | **64명** | **[권장 안전값]** 단일 AreaTick 예산과 결합 |
| 상한 도달 | 신규 생성 거부 | **[권장 구현 계약]** 이미 존재하는 장판은 조기 제거하지 않음 |
| 기본 피해 Trigger | `OnDamageApplied` | **[현재 호환성 우선]** 실제 HP 피해 양수·생존 대상이면 화상 추첨. 0피해 접촉도 허용하려면 이후 Trigger 변경 별도 검토 |

##### 14.2 장판 생성 트랜잭션과 상한 소유권

`UAreaWeaponEffectDataAsset`은 효과별 상한 `MaxActivePerSourceAndEffect`를 가질 수 있다. **월드 전체 상한은 공통 전투 설정/기존 Subsystem에서 한 곳에서만 소유**한다. 각 장판 DA마다 제각각 `MaxActiveWorld`를 복사하면 상충하는 전역 한도가 생기므로 금지한다.

장판 생성 절차의 권장 순서:

1. 유효한 `OnDamageApplied` 이벤트와 설치 가능 위치를 확인한다.
2. 활성 장판 등록부에서 **해당 Pet·EffectId와 월드 전체** 상한을 검사한다. 가득 차면 장판 효과를 실행하지 않는다. 직접 무기 피해는 정상 유지한다.
3. 생성 가능하다면 Binding의 30% 확률을 추첨한다.
4. 성공한 경우 **상한 슬롯을 원자적으로 예약**한다. 단일 게임 스레드라도 중첩 콜백·재진입에서 두 번 확보하지 않도록 예약과 Actor 활성화를 하나의 트랜잭션으로 관리한다.
5. 바닥 위치 확인, Actor 풀 획득/Spawn, 스냅샷·Lease·FX 초기화에 성공하면 슬롯을 활성 등록으로 전환한다.
6. 어느 단계에서 실패하더라도 **예약 슬롯을 즉시 반납**하고 부분 생성된 Actor/FX를 정리한다. 실패한 장판 생성으로 전역 카운트가 증가하지 않아야 한다.
7. Actor 종료/풀 반환 시 등록부에서 해당 `AreaInstanceId + ActivationGeneration`을 대조해 **한 번만** 슬롯을 해제한다. 월드 정리와 타이머 종료가 겹쳐도 이중 감소하지 않는다.

최초 30% 확률은 **상한 검사를 통과한 적중에 대한 발동 확률**이다. 상한이 가득 찬 적중에서 추첨을 생략하는 정책은 실제 전체 적중 대비 장판 생성 빈도를 제한하며, 이를 의도적인 정책으로 문서화한다. 이미 존재하는 장판을 제거하는 `ReplaceOldest`는 30초 지속 규칙과 충돌하므로 사용하지 않는다.

##### 14.3 시간·틱 순서·비정상 프레임 처리

**정상적인 월드 실행에서의 확정 시계:** 생성 직후(t=0) 공격 0회 → 첫 타이머 콜백(t≈1)에 공격 1회 → t≈2에 2회 → … → t≈30에 30번째 피해 처리 → 동일 콜백 후 Timer 제거·Actor 종료. **30초 만료 타이머와 1초 공격 타이머를 별개로 동시에 등록해 마지막 공격 순서가 경쟁하게 만들지 않는다.**

- `AttackTickIndex`는 0으로 초기화한다. 각 정상 Timer 콜백의 공격 전에 `++AttackTickIndex`를 수행하고 해당 틱에 대한 새 Scope를 발급한다.
- `MaxTicks=30`는 `DurationSeconds/TickIntervalSeconds`가 정확히 나누어지는 B무기 설정에서 사용한다. 일반 장판으로 확장할 때는 시간 비율/끝점 포함 정책을 별도 검증한다.
- 게임 시간 기준 `SpawnWorldTime`, `ExpireAt`도 함께 보관한다. UE Timer는 프레임 단위로 실행되므로 콜백이 실제 1.000초에 정확히 실행됨을 보장하지 않는다.
- 심각한 프레임 지연·일시정지·월드 종료로 만료 시간이 경과했을 때 **누락된 모든 틱을 한 프레임에 몰아서 실행하지 않는다**. 정상 실행에서 30회의 공격을 목표로 하되, 중단·세계 종료·심각한 시간 지연이 발생하면 설정된 30초 수명을 더 우선하고 기록 후 종료한다. 정상 범위 내 마지막 틱은 공격 후 회수한다.
- `Pause`와 Time Dilation은 **게임 시간** 기반으로 따르는 것을 초기 기준으로 한다. 실제 일시정지에도 반드시 30초가 흐르도록 할 요구가 생기면 별도 World/Real Time 시계 정책이 필요하다.
- 초기화 전에 타이머가 실행되지 않도록 Timer 등록은 스냅샷·Asset Lease·상한 슬롯과 Component 유효성 확정 뒤에 한다.
- `EndPlay`와 풀 반환에서는 Timer Handle을 정리하고 ActivationGeneration을 무효화한다. 과거 세대의 지연 콜백은 즉시 무시한다.

##### 14.4 각 틱의 공격·화상 재적용 실행 계약

1. 장판마다 **자기 범위**에서 적중 후보를 조회한다. 같은 장판의 같은 틱에서만 동일 대상의 중복 Component hit를 제거한다. **다른 장판과 대상 방문 집합을 공유하지 않는다.**
2. 현재 활성 세대와 대상 정책을 검증한다. 처리 상한이 넘으면 사전에 정한 안정적인 우선순위(거리, 안정된 대상 ID 등)로 대상 일부만 처리하며 생략 건수를 기록한다.
3. 해당 틱의 Pet 스냅샷으로 `AreaTickAttackSpec` 하나를 생성한다. `OnHitEffects`는 장판 Effect DA의 Binding 배열이며, **원래 B무기의 장판 생성 30% Binding을 복사하지 않는다.**
4. 매 틱 별도의 `AttackInstanceId`, `ProcAttackScopeId`, `CascadeId`, `AreaTickIndex`를 발급한다. 각 유효 대상에게는 별도 `AttackId`로 `FCombatHitRequest`를 구성한다.
5. `ResolveHit`에서 대상의 실제 피해를 확정하고, `OnDamageApplied` 조건이 성립하면 Executor가 **그 대상에 대한 화상 20%를 새로 추첨**한다. 화상 상태가 이미 있는지 여부로 RNG 호출을 건너뛰지 않는다.
6. 성공 시 `TryApplyStatus(Chance=1.0)` 요청을 보낸다. Status Component는 `(대상 활성화 세대, Burning Tag)`로 기존 화상 런타임 상태를 조회한다.
7. 상태가 없다면 **새 Burning 1개**를 생성하고 지속 시간/DoT 타이머를 시작한다. 상태가 있다면 **기존 상태의 `ExpireAt = Now + BurningDuration`만 갱신하고**, 다음 DoT 피해 예정 시각·현재 진행 중인 Timer를 유지한다. 수명이 이미 끝난 상태라면 신규 적용이다.
   - 기존 컴포넌트가 **만료 전용 Timer**를 사용한다면 그 만료 예약만 새 `ExpireAt`에 맞춰 연장한다. 이는 *DoT 피해 Timer 리셋 금지*와 충돌하지 않는다. 컴포넌트가 하나의 공통 틱 관리자를 사용한다면 상태 만료 시각 비교값만 변경한다.
8. **실패한 확률 추첨**은 화상 만료 시각·다음 DoT 타이머·중첩 수를 변경하지 않는다. **성공한 재적용**은 새로운 독립 Burning 객체/Timer를 무제한 생성하지 않는다.
9. 화상 DoT 피해도 기본 공격 출처를 갖되 `Origin=DamageOverTime` 및 `OnHitEffects=[]`로 전달한다. 이 DoT가 장판의 화상 Binding이나 최초 무기의 장판 생성을 다시 추첨하지 않는다.

**범위와 확률을 혼동하지 않는다.** 하나의 장판이 같은 초에 적 세 명을 공격하면 20% 화상 시도는 세 번이고, 겹친 별도 장판 두 개가 같은 적 한 명을 공격해도 각 장판에서 한 번씩 시도한다. 기존 화상은 **시도 거부 조건이 아니다**. 단, 화상 면역, 대상 사망, 무효 세대, 효과 DA에서 정의된 별도 자격 요건은 정상적으로 적용한다.

##### 14.5 화상 재적용 성공 결과·피해 귀속

**결과 타입 권장:** `EStatusApplyResult::{AppliedNew, RefreshedExisting, RejectedImmune, RejectedInvalidTarget}`. 확률 실패는 Executor 수준에서 종료되므로 상태 컴포넌트 호출 자체가 없어도 된다. `RefreshedExisting`는 **성공적인 재적용**으로 취급하되 신규 상태 개수가 증가한 것으로 집계하지 않는다. VFX/이벤트의 `New`와 `Refresh`를 구분하여 중복 부착 FX를 만들지 않는다.

**한 대상의 Burning 런타임 상태는 기본적으로 하나만 유지한다.** 화상은 기존 `UCombatStatusEffectComponent`의 Tag 기반 상태 관리 구조를 그대로 활용한다. 무기별·장판별 화상 피해 인스턴스를 별도로 만들지 않으므로 DoT 틱 수는 장판 개수에 비례해 증가하지 않는다. **장판 직접 피해만** 장판 개수에 따라 독립적으로 중첩된다.

**피해 귀속의 권장 기본안:** 다른 Pet이 화상을 재적용하면 마지막으로 성공한 적용의 `SourcePetInstanceId`와 **해당 시점에 명시적으로 받은 화상 DoT 피해 스냅샷**을 하나의 Burning 상태에 기록한다. 이후 DoT/처치 기여는 그 출처에 귀속한다. 이미 예약된 **다음 DoT 피해 시각은 변경하지 않는다.** 다중 Pet 경쟁에서 마지막 적용자에게 기여가 이전될 수 있으므로, 이는 사용자 확정 규칙이 아니라 **출처 귀속을 비워두지 않기 위한 정책 제안**이다. 실제 기존 보상/DoT Attribution 구현 확인 후 M02에서 고정한다.

```text
대상 X, Burning Duration = 5초, DoT Interval = 1초

t=2.0 : 장판 A, 화상 추첨 성공
        Burning 생성: ExpireAt=7.0, NextDotTickAt=3.0

t=3.0 : 장판 A, 화상 추첨 실패
        ExpireAt=7.0 유지, DoT 예정 시각 유지

t=4.0 : 장판 B, 화상 추첨 성공 (이미 Burning)
        Burning 재적용: ExpireAt=9.0, 기존 DoT 주기 유지
        새 Burning 인스턴스 생성 없음, 추가 DoT Timer 생성 없음

t=5.0 : 화상 DoT 정상 1회 실행(예시)
```

**주의:** 같은 프레임에 장판 공격 Timer와 DoT Timer가 모두 기한에 도달할 수 있다. 재적용은 DoT Timer를 Clear/Reset하지 않으며, 각 Scheduler는 중복 실행이 일어나지 않도록 자기 `NextTickAt`을 기준으로 처리한다. 재적용이 성공할 때마다 `NextDotTickAt=Now+1s`로 초기화하면 DoT 피해가 계속 연기되는 버그가 발생할 수 있다.

##### 14.6 장판 종료·풀 정리 체크리스트

- `AreaInstanceId + ActivationGeneration`에 맞는 활성 장판 등록 슬롯을 **정확히 한 번** 반납한다.
- 반복 Timer Clear, 미처리 콜백 무효화, Overlap/Collision 비활성화.
- Niagara Loop Stop, 관련 Audio Stop, FX 핸들 반환. 필요한 종료 연출은 별도 FX 수명으로 관리.
- `FCombatAttackSpec`/Pet 스냅샷, Effect DA/Actor 클래스 참조, Asset Lease, 타깃 캐시, 틱 카운터, 남은 시간, 상태 플래그를 제거·초기화.
- 풀 반환 후 재사용하는 장판은 **새 AreaInstanceId, 세대, 스냅샷, 첫 틱 1초 지연**을 다시 받아야 한다. 이전 장판의 남은 공격 예정 시각을 재사용하면 안 된다.
- Pet 장비 변경/사망(Downed)은 기본적으로 기존 장판을 조기 종료하지 않는다. 명시적 레벨 이동·월드 종료에서는 모든 장판을 안전하게 정리한다.

##### 14.7 밸런스·성능의 기획상 결과

- 한 대상이 30회의 유효 틱을 모두 맞는다면 화상 확률 `p=0.10` 예시의 최소 한 번 성공 확률은 `1-(1-0.10)^30 ≈ 95.76%`다.
- B 기본값 `p=0.20`의 30회 최소 한 번 성공 확률은 `1-0.8^30 ≈ 99.88%`다.
- 20% 장판 3개가 같은 적을 한 번씩 공격하면 최소 한 번 화상 성공 확률은 `1-0.8^3 = 48.8%`다.
- 위 식은 모든 대상 적중이 유효하고 추첨이 독립이라는 가정에서만 성립한다. 면역·사망·상한·방어·장판 탈출 등을 포함한 실제 확률과는 다르다.
- 장판 3개가 하나의 적을 공격하면 **직접 장판 피해는 3회**다. 그러나 화상은 기본적으로 대상의 **단일 Burning 상태**가 갱신될 뿐 화상 DoT Timer가 3개가 되지 않는다.
- 세계 최대 48개×장판 틱 최대 64대상이라면 **초당 최대 약 3,072개의 대상 피격 처리 시도**가 가능하다(모두 제때 동작·각 장판이 최대 대상을 찾는 가정). 단순 Timer 사용만으로 이 비용이 제거되지는 않는다.
- Unreal Insights를 통한 CPU·메모리 관찰 이후 3/48/64 수치를 조정한다. **장판 병합·AoE 무기 호환성 제한은 이번 기획 범위가 아니다.**

---

#### 15. [필수 개선안 5] 피해 계산 파이프라인·E/H 효과·수신자 책임

##### 15.1 정확한 단계 계약

**목적:** 이전 기획의 `BeforeDamage(H)`는 "피해 전"이라는 뜻만 정의되어 있어 E의 속성 보너스·치명타·피격자 방어/속성 저항 중 어느 지점에 곱해야 하는지가 불명확했다. 이번 개정에서는 계산상의 단계 순서까지 고정한다.

| 단계 | 이름 | 입력 → 출력 | 책임·예외 |
|---|---|---|---|
| 0 | 유효 명중·대상 세대 | `FCombatHitRequest + AttackSpec` → 유효성 | `FCombatHitResolver`. 무효 타깃에 대해서는 BeforeDamage/HP/적중 효과 실행하지 않음 |
| 1 | 기본 공격 피해 | 생성 당시 Pet 공격 스탯·Weapon 계수 → `BaseDamage` | **공격 스냅샷**. 원본 기본타/폭발/장판 모두 동일 수치 입력 계약 |
| 2 | 공격자 속성 보너스 | `BaseDamage` + E FireBonus 등 → `AttackerModifiedDamage` | 기존 속성/Stat 계산 로직과 중복 곱셈 금지. 기본값 `1+동일 계열 가산 보너스 합계` |
| 3 | 치명타·기타 공격측 배율 | `AttackerModifiedDamage` → `PreHitModifiedDamage` | 치명타 확정 시점은 **공격 생성 당시 Snapshot**을 우선 사용. 파생 공격의 치명타 정책은 해당 Effect DA에서 정의 |
| 4 | **`BeforeDamage`** | `PreHitModifiedDamage` × H의 일반/보스 배율 → `IncomingDamage` | 유효 타깃의 Normal/Boss 분류는 **피격 시점**, H 효과 Binding의 존재·수치는 **공격 생성 시점** 기준 |
| 5 | 피격자 방어·속성 저항 | `IncomingDamage` → `MitigatedDamage` | **대상 수신자**의 기존 계산식. 수식 자체를 이번 기획에서 무단 교체하지 않음 |
| 6 | 보호막·HP 적용 | `MitigatedDamage` → Shield 변화·실제 HP 감소량 | **대상 수신자**. 회복·버프는 별도 수신 계약이며 음수 피해로 구현하지 않음 |
| 7 | 결과 캡처 | 실제 피해·사망·세대 → `FCombatHitResult` | Enemy 풀 반환·사망 보상 이전의 권위 있는 결과를 유지 |
| 8 | 적중 결과 효과 | `HitResult + AttackSpec.OnHitEffects` → 효과 Action | **EffectExecutor**. Trigger가 만족한 Binding만 해당 ProcScope에서 판정 |

**주의:** 위 표는 프로젝트에서 사용할 권장 표준 순서다. UE 엔진 자체가 특정 RPG의 치명타/방어력/저항 순서를 강제하지 않는다. 현재 `UPetCombatComponent`와 `ABaseEnemyCharacter`의 속성/저항 수식에 맞추어 함수가 실제로 *어디에서* 단계 2·3·5를 실행하는지를 조사한다. 같은 FireBonus를 공격자와 수신자가 중복 적용하지 않는다.

##### 15.2 명확한 H무기 예시

`H`의 `EventEffects` 중 `BeforeDamage` Binding은 원본 공격 생성 시 `FCombatAttackSpec.BeforeDamageEffects`로 스냅샷된다. 피격 시 Resolver가 명시적인 Enemy 카테고리로 분기한다.

- **일반 몬스터:** 기존 공격에 200% *증가*이므로 `×3.0` (원래 피해의 300%).
- **보스:** 원래 공격력의 50%로 제한하므로 `×0.5`.
- **적용 위치:** 치명타·공격자 보너스가 적용된 뒤, 피격자 방어·저항 전.
- **대상 판별:** 적 Actor 이름 문자열이 아니라 Enemy DA 카테고리/전투 태그. 분류 누락 대상의 처리(예: 기본 ×1.0)는 명시적으로 정한다.
- **파생 공격:** H의 BeforeDamage Binding은 폭발/장판 등 하위 공격에 자동 상속되지 않는다. 해당 효과를 파생에도 적용할 디자인이라면 **새 공격 Spec에 명시적으로 구성**한다.

계산 예시(방어·저항이 없다고 가정): 기본 피해 100, Fire 속성 가산 보너스 +20%, E 추가 +30%, 치명타 ×2가 이미 확정된 경우:

```text
BaseDamage       = 100
Fire bonus pool  = 1 + 0.20 + 0.30 = 1.50
After Element    = 150
After Critical   = 300
H Normal         = 300 × 3.0 = 900   (방어·저항 계산 전)
H Boss           = 300 × 0.5 = 150   (방어·저항 계산 전)
```

E의 +30%를 별도 최종 곱셈 `×1.3`으로 처리한다면 이 예제의 값은 달라진다. 이 문서는 **동일 FireDamageBonus 계열 가산**을 권장 기본안으로 채택한다. 실제 기존 `FireDamageBonus` 저장·계산 방식을 먼저 검사해야 한다.

##### 15.3 `OnDamageApplied`는 유효 충돌과 구분

- `OnHitConfirmed`: 타격 후보와 대상 정책 검증 성공. 방어/무적/보호막으로 실제 HP 피해가 0일 수 있다.
- `OnDamageApplied`: **실제 HP 감소량이 양수**로 확정된 경우. 기존 `OnDamageStatusEffects` 호환과 B 화상은 이 Trigger가 기본이다.
- `OnKill`: 해당 활성화 세대에서 사망이 새로 확정된 경우. 중복 보상/사망 이벤트 없음.

**장판 화상은 사용자에게서 "매 틱 재추첨"을 확정받았지만 "무적 대상이 피해 0이어도 화상 발동"까지 확정받은 것은 아니다.** 따라서 현행 무기의 상태이상 발동 의미를 보존하여 `OnDamageApplied`를 사용한다. 추후 무피해 접촉에도 상태 부여할 디자인이 생기면 Binding Trigger만 `OnHitConfirmed`로 변경할 수 있다.

##### 15.4 대상 사망·풀 반환의 순서

현재 적은 피해 후 즉시 사망 보상 방송·풀 반환이 가능하므로, 아래 순서를 설계 계약으로 지킨다.

1. 타격 대상 Actor·현재 풀 세대 확인.
2. 실제 수신자 계산 결과(HP 감소, 사망 예정 여부) 확보.
3. **새 `FCombatHitResult`에 값과 해당 세대를 복사**해 스냅샷 확정.
4. 수신자의 기존 죽음·보상·풀 반환 경로는 정확히 한 번 실행.
5. Executor는 결과 스냅샷을 사용하여 Trigger 판단. 효과 Action이 대상 Actor를 다시 사용해야 하는 경우 **새로운 약참조·세대 유효성 재확인**.

기존 `TakeDamage` 반환 `float`만으로는 처치 결과를 항상 알 수 없으므로, 기존 인터페이스를 단계적으로 감싸는 Adapter 또는 대상이 사망 처리 전에 결과를 채울 수 있는 별도 수신 계약을 구현한다. 대상이 풀에 반환된 뒤 `GetHealth()`를 읽어 결과를 역추론하지 않는다.

---

#### 16. [필수 개선안 7 · 개선안 6 제외] 런타임 안전 예산·처리 범위

##### 16.1 예산은 세 범위로 분리

1. **Immediate Cascade Budget:** 폭발·연쇄·낙뢰 같은 즉시 파생 처리 묶음. `CascadeId` 단위로 신규 파생 공격 깊이·수·피격 처리 수를 제한한다.
2. **Single Area Tick Budget:** 장판이 매 1초 만드는 한 번의 공격. 그 틱의 탐색·타격 대상 수를 제한하며 새로운 `CascadeId`를 사용한다.
3. **Persistent Area Capacity:** 30초 동안 실제 월드에 존재하는 `AWeaponDamageAreaActor`의 전체 수와 Pet·Effect별 수를 제한한다.

**하나의 `RootAttackId`에 총 32 Spec 생성 제한을 30초 전체에 누적해서는 안 된다.** B 장판은 30번 독립적인 공격을 방출하므로 틱마다 Cascade 예산을 새로 부여한다. Root는 계보 추적용으로 보존할 수 있다.

##### 16.2 엔지니어링 안전 기본값

| 이름 | 초기값 | 계산 기준 | 초과 시 처리 |
|---|---:|---|---|
| `MaxCascadeDepth` | 4 | 새 파생 공격 Spec을 생성하는 **그래프 중첩 깊이**, 최초 기본 공격 깊이 0 | 추가 하위 공격만 생성하지 않음 |
| `MaxDerivedAttackSpecsPerCascade` | 32 | 동일 Cascade 안에서 새로 생성한 파생 Spec 수 | 초과 Spec 생략 |
| `MaxHitRequestsPerCascade` | 128 | 해당 즉시 Cascade에서 Resolver에 요청하는 타격 총 수 | 초과 대상의 추가 타격 생략 |
| `MaxTargetsPerAreaQuery` | 64 | 폭발 또는 장판 틱의 **단일 범위 조회**에서 허용할 최대 대상 수 | 거리·안정적 ID 등 정의된 순서로 상위 대상 처리 |
| `MaxActivePerSourceAndEffect` | 3 | Pet·장판 효과 유형별 활성 Actor 수 | 새 장판 생성 거부 |
| `MaxActiveAreaActorsWorld` | 48 | 월드 전체 등록된 무기 피해 장판 Actor | 새 장판 생성 거부 |

값 4/32/128/64/3/48은 **최초 구조 검증용 권장값**이다. 제품 출시 기준의 확정 성능 목표가 아니다. 실제 Pet 수·적 밀도·이펙트 동시 수·플랫폼 목표 프레임 시간을 측정한 뒤 조정한다.

**D무기 8번 연쇄 공격과 `MaxCascadeDepth=4`의 관계:** 한 `Chain` 효과 Action 내부에서 수행하는 8회의 Hop은 **새 효과 DA 그래프를 8단 내려가는 것과 다르다.** 체인 효과의 `JumpCount=8`은 정상이며, `HitRequests` 예산 내에서 8번 타격할 수 있다. 다른 효과가 매 Hop마다 새 Effect Action을 발동해 추가 Spec을 만드는 경우에만 실제 파생 깊이·수 예산을 계산한다.

##### 16.3 예산 소진 시의 불변 규칙

- 원본 기본 공격이 이미 준 피해는 **되돌리지 않는다**.
- 생성 한도를 초과하는 **새로운 파생 공격만** 건너뛴다. 효과 실행기의 콜백을 무한 반복·무한 재귀하지 않는다.
- 같은 프레임에 정해진 대상 우선순위가 일관되도록 거리·정렬용 안정 ID를 사용한다. 무작위 Overlap 반환 순서만 믿고 처음 64명을 처리하지 않는다.
- `CascadeId`, `RootAttackId`, EffectId/BindingId, 현재 카운터와 한도, 생략 수를 개발 로그·ImGui로 관찰할 수 있게 한다.
- 생략된 적중이 `OnKill`·통계·보상까지 발생했다고 기록하지 않는다. 실제로 처리된 HitResult만 반영한다.
- 장판/발사체 Actor 풀 반환과 무기 교체 후 이전 예산·캐시가 새 공격에 전파되지 않는다.

##### 16.4 개선안 6과의 경계

이번 개정에서는 다음을 **의도적으로 구현하지 않는다**.

- `AllowedWeaponTypes`, `AllowedDeliveryType`, `AllowedWeaponClasses`에 따른 효과 사용 허용/차단.
- 한 스윙의 여러 적중에 폭발이 연결됐을 때 "폭발은 한 번만" 실행하도록 하는 공통 중복 발동 정책.
- 관통 빔·근접 광역 무기에 잘못된 효과 Binding을 붙였는지 검사하는 에디터 호환성 Validator.
- 모든 AoE Binding을 `PerAttack`으로 강제 변경하는 정책.

위의 **개별 효과 기획 문제**는 현재 A를 단일 적 발사체에만 부여하는 콘텐츠 규칙으로 제어한다. 반면 예산 32/128/64는 예기치 못한 연쇄 폭주로부터 게임 실행을 보호하는 **공통 운영 안전장치**이므로 제외하지 않는다. 이 구분을 코드 리뷰와 문서 검토 기준에도 유지한다.

---

#### 17. Mermaid — 장판 생성 상한·독립 공격·화상 재적용

##### 17.1 장판 생성과 종료

```mermaid
flowchart TD
    A["B무기 유효 적중"] --> B{"장판 슬롯 여유?"}
    B -- "없음" --> Z["직접 공격만 확정·장판 없음"]
    B -- "있음" --> C{"30% 추첨 성공?"}
    C -- "실패" --> Z
    C -- "성공" --> D["슬롯 예약·AreaActor 활성화"]
    D --> E["Pet 스냅샷·장판 DA·Lease 저장"]
    E --> F["t=0 피해 없음·1초 Timer 시작"]
    F --> G["t=1..30 AreaTick 공격"]
    G --> H{"30번째 공격 완료?"}
    H -- "아니요" --> G
    H -- "예" --> I["타이머·FX·Lease·슬롯 정리"]
```

장판의 30% 생성 Binding은 **최초 무기 공격 Spec**에 속한다. 장판 틱에는 **장판 효과 DA의 `OnHitEffects`**만 들어가므로 30% 장판 생성 Binding이 다시 평가되지 않는다. 상한은 생성 전에 확인한다. 정상 30초 완주 시 t=30의 공격을 처리하고 반환한다.

##### 17.2 매 틱의 대상별 피격·화상 재적용

```mermaid
flowchart TD
    A["AreaInstanceId · TickIndex 갱신"] --> B["이번 틱의 AttackSpec 생성"]
    B --> C["장판 자체 SphereOverlap·대상 중복 제거"]
    C --> D["대상별 HitRequest → 공통 Resolver"]
    D --> E{"실제 HP 피해 양수·생존?"}
    E -- "아니요" --> Z["이 대상의 화상 시도 없음"]
    E -- "예" --> F{"화상 20% 새 RNG 성공?"}
    F -- "아니요" --> Z
    F -- "예" --> G{"Burning 상태 활성?"}
    G -- "아니요" --> H["Burning 1개 생성·DoT 시작"]
    G -- "예" --> I["ExpireAt 갱신·DoT 주기 유지"]
    H --> J["결과 기록·다음 대상 처리"]
    I --> J
```

**중요:** 위 다이어그램의 `Burning 상태 활성?` 판정은 **확률 추첨 뒤에만** 있다. 따라서 이미 화상인 적에게도 새로운 20% 확률을 적용한다. 성공해도 기존 상태를 **갱신**하므로 새로운 독립 DoT 타이머를 추가하지 않는다. 같은 대상이 여러 장판에 포함되면 **장판별로 이 다이어그램을 독립 실행**한다.

##### 17.3 데이터·소유권·메모리 수명 관계

```mermaid
flowchart TD
    A["DT Weapon Row"] --> B["Weapon DA · BaseWeapon 자식"]
    B --> C["기본 AttackSpec · Root ProcState"]
    C --> D["HitResolver · EffectExecutor"]
    D --> E["Area Effect DA · Asset Lease"]
    E --> F["AWeaponDamageAreaActor · 30초 수명"]
    F --> G["틱별 AttackSpec · 새로운 Proc Scope"]
    G --> D
    D --> H["피격자 HP · Status Component"]
    H --> I["단일 Burning 상태 · ExpireAt 갱신"]
```

**수명 경계:** Root ProcState는 초기 발사체·즉시 파생 구간이 끝나면 사라질 수 있다. 장판 Actor는 별도 **불변 피해 스냅샷·효과 DA·Asset Lease**를 보유하므로 30초 동안 독립적으로 공격한다. `RootAttackId`는 최초 기원을 가리키지만 **Root ProcState의 생존을 강제하지 않는다.**

---

#### 18. 최종 마이그레이션 체크리스트 — P07/P08 실제 작업 계획

##### M00 — 기존 구현 고정·회귀 기준선

- [x] 현행 브랜치/커밋/엔진 버전(문서 원본은 UE5.8.4, `feat/pet-system` 분석 기준) 재확인. 이 문서 작성 단계에서 기존 분석이 최신 코드와 일치한다고 추정하지 않는다.
- [x] `UPetWeaponItemDataAsset.OnDamageStatusEffects`, `FPetAttackInfo`, `FCombatDamageContext.StatusEffects`, `TryApplyStatus`, `ABaseEnemyCharacter::TakeDamage`, Projectile 풀 종료 흐름과 실제 DA 필드 기록.
- [ ] 기존 상태이상 0/100%·실피해 양수·DoT 거부·적 사망 보상·Pet 스탯/Fire 보너스 순서 테스트 기준선 확보.
- [x] 실제 애셋 경로와 기존 Niagara/Sound `FPrimaryAssetId` 규칙 기록. 변경할 원본 에셋/현재 Binding 값 목록 작성.
- [ ] 신규 기획의 **권장값**(장판 상한 3/48, 안전 예산 4/32/128/64)을 설정 DA로 넣기 전에 현재 프로젝트의 적·Pet 수 및 목표 하드웨어 부하 예측 확인.

**M00 Gate — 기록 마감, 통과 보류.** 무기 DA 5종과 Pet 자동화 10/10을 확보했다. PIE에서 직격 21회, 처치 보상 7회, 상점 구매 4회, 종료 시 무기·타이머·대상 잔류 0을 확인했다. 같은 기준 버전의 화상 자연 만료·레벨업 보상 지급, 종료 직후 미저장 패키지 수, 대표 부하·목표 하드웨어는 미확인이다. 이후 빌드에서 관측한 결과는 해당 빌드의 회귀 증거로 기록한다.

##### M01 — 공통 전투 계약·사전 로드·가변 상태·안전 예산

- [x] `FWeaponEffectBinding`, `WeaponDA.OnHitEffects`, `EffectDA.OnHitEffects`, `WeaponDA.EventEffects` 정의. M01-B2에서 구현하고 기존 `OnDamageStatusEffects` 유지.
- [x] `AttackInstanceId`, `ProcAttackScopeId`, `CascadeId`, `RootAttackId`, 대상별 `AttackId`의 의미·복사 지점·풀 초기화 테스트 추가. M01-B1에서 동일 기본 공격의 두 탄, 개별 타격, 풀 반환·재사용을 검증.
- [x] `FRootAttackRuntimeState`의 성공·실패 `PerAttack` 캐시와 `FPetAttackInfo` 공유 포인터 계약 추가. M01-B2 격리 자동화에서 범위·소유자·바인딩별 독립 판정과 반복 타격의 캐시 확인.
- [x] M01-C에서 실제 `BuildAttackInfo`가 준비 효과를 스냅샷하고 루트 실행 상태를 연결. 실제 `OnAttack` 첫 탄과 같은 스냅샷을 받은 시험용 둘째 탄의 상태·Lease 공유, 장착 인스턴스별 `PerWeaponCooldown` 독립·만료 검증.
- [x] 공통 `FCombatHitResolver::ResolveHit`와 사망/풀 반환 전에 확정되는 `FCombatHitResult` Adapter 추가. M01-A 발사체 연결, 기존 TakeDamage 경로 및 격리 자동화 검증.
- [x] M01-B2에서 공격자 보정이 반영된 스냅샷 → `BeforeDamage` → 저항·HP → 결과 확정 → 상태이상 순서 검증. 격리 Fixture는 220 × 3 × 0.75 = 495 및 면역·처치 분기 확인.
- [ ] H/E 실무기 데이터 및 Normal/Boss별 배율 검증.
- [x] M01-B2 `IsDataValid`로 배열과 트리거 불일치, 두 배열 간 중복 ID, 참조 누락, 순환 및 말단 제약 검증. 공유 말단은 허용. 실제 DA 레지스트리 검증은 데이터 이전 단계에서 수행.
- [x] M01-C에서 현재 무기·효과 정의의 참조 폐포 비동기 준비, 요청·대상 재검증, 기존 동기 지급 연결. 실제 디스크 `DA_Status_Plague`의 요청 전 미로드와 완료 후 로드를 확인했고, 교체 후 두 탄이 각각 66 피해를 준 뒤 마지막 Lease가 해제됨.
- [ ] PIE에서 상점 구매와 레벨업 보상 각각의 요청·대상 재검증, 지급 1회, 구매 시 골드 차감 및 지급 무기의 실제 전투까지 추적한다. C 단계 PIE에서 확인한 범위는 호환 스폰 Pet 1마리, Fire 시작 무기, 종료 정리 및 미저장 패키지 0이다.
- [x] M01-B2에서 `CascadeId`별 C++ 기본 한도 4/32/128/64와 초과 시 파생 타격만 생략하는 로그 추가. 격리 자동화에서 깊이·스펙 수·피격 수와 기본 타격 유지 확인.
- [ ] 공간 쿼리 64개 제한의 실제 적용 검증은 M03. 기본값의 외부 설정 반영은 부하 검증 후 확정.
- [x] `const FCombatAttackSpec&`를 Resolver와 Executor로 전달. M01-B2 격리 호출 경로에서 각 타격이 같은 스펙을 참조하고 신규 효과 배열을 복사하지 않는 코드 확인. 실제 범위 타격 측정은 M03.

**M01 Gate — 공통 구현 완료, 통합 인수 대기.** A/B1 자동화 각 11/11, B2 14/14, C 17/17 및 UE 5.8.4 Editor 빌드를 확인했다. C 자동화에서 비동기 리소스 준비 → 완료 시 요청·대상 재검증 → 기존 동기 지급을 확인했다. 실제 첫 탄과 시험용 둘째 탄은 무기 교체 후 총 132 피해를 주고 마지막 Lease를 해제했다. 실제 파생 타격의 동일 Resolver 사용, 공간 쿼리 상한, 첫 타격 동기 로드 유무는 M03에서 확인한다. 기존 Pet/Enemy 피해·보상·풀링과 상점·레벨업 PIE 결과를 함께 대조한다.

##### M02 — 상태이상을 단일 무기 효과로 마이그레이션

**재개 순서** — M02-1~4 완료. Fire·Water·Ice 이전과 운영 무기 회귀를 검증했으며 다음 작업은 M03이다.

**M02-2 검증** — RunId=`20261201_154314_KST_aafd63d`. Fire의 `OnHitEffects`는 `ApplyBurning` 1개(`BindingId=DA_Weapon_Fire_01_ApplyBurning`, `OnDamageApplied`, `PerHitTarget`, `Chance=0.25`, `CooldownSeconds=0`)이며 구형 항목은 0개다. `/Game/Data/WeaponEffects/DA_WeaponEffect_ApplyBurning`의 `StatusDefinition`은 기존 `DA_Status_Burning`을 가리킨다. 두 DA를 저장 후 디스크에서 다시 로드했고 Data Validation 2/2, 동일 입력 재실행 시 바인딩 1개·재저장 0건·패키지 해시 일치를 확인했다. Fire 복구 기준은 `aafd63d`의 blob `e7c8bd6`이다. 나머지 운영 무기 4종과 기존 Burning DA는 원본 blob과 일치한다. 로그는 `M02/20261201_154314_KST_aafd63d/P07_M02_Validation.log`에 있다.

**M02-3 검증** — RunId=`20261201_161000_KST_aafd63d`. Fire 발사체에 바인딩 1개와 구형 항목 0개가 들어가며, 유효 적중에서 25% 판정은 한 번 추첨한다. 구형·신규 0%·100%, 신규 경로 실피해 0·치명 직격·중복 타격·이전 세대 차단을 검증했다. 기본 화상은 5초 동안 한 상태로 유지되고 1~4초 주기 피해 뒤 만료 경계에서 추가 피해가 없다. 재적용 성공은 만료 시각과 출처만 갱신하며, 실패는 만료·다음 피해 시각·출처를 보존한다. 같은 월드 프레임의 두 처리 순서에서 틱 중복·누락 0을 확인했다. 이후 화상 피해와 처치는 마지막으로 화상 적용에 성공한 Pet에 귀속한다. 성공 시 `Pet_02`, 실패 시 `Pet_01` 처치와 사례별 EXP +10·골드 +20 한 번을 확인했다. Fire 단독 1/1, `BornToEndure.Pet` 18/18. 실제 발사체를 생성해 충돌 진입점을 호출한 자동화이며 PetTest PIE·ImGui는 미실행이다. 로그는 `M02/20261201_161000_KST_aafd63d/P07_M02_Validation.log`에 있다.

**M02-4 검증** — RunId=`20261201_162226_KST_aafd63d`. Water `ApplyWet` 50%와 Ice `ApplyFrostbite` 25%를 이전했다. 각각 `OnHitEffects` 1개, 구형 항목 0개, 고정 `BindingId`, 기존 상태 DA 참조를 디스크에서 재조회했다. Data Validation 4/4, 재실행 중복·재저장 0, Fire·Lightning·Wind 및 기존 상태 DA 해시 일치를 확인했다. 운영 무기 단독 1/1과 Pet 전체 19/19 통과. PetTest에서는 사용자 ImGui 조작과 엔진 로그로 Fire 화상 생성·자연 만료, Water 상점 지급 1회와 골드 537→497, Ice 레벨업 지급 1회와 골드 차감 0을 대조했다. 지급 후 Water·Ice 적중에서 젖음과 동상을 각각 확인했고 동상 적용·제거 시 이속 300→240→300을 확인했다. 동상의 자연 만료는 자동화에서 확인했다. PIE 종료 후 Pet 3기의 무기·타이머·대상 잔류 0, 미저장 패키지 0이다. 로그는 `M02/20261201_162226_KST_aafd63d/P07_M02_Validation.log`에 있다.

| 번호 | 작업 | 다음 번호로 넘어갈 증거 |
|---|---|---|
| M02-1 | 운영 무기 DA 5종을 읽고 M00 원본과 대조 | 무기별 경로·기존 상태 DA·Chance·배열 개수·복구 기준을 기록. 차이는 편집 전 확인 |
| M02-2 | Fire 한 종의 구형 항목을 신규 Binding으로 이전 | 저장 후 재조회한 Burning 25%, 고정 BindingId, 대응 구형 항목 0개. 재실행 시 중복 0 |
| M02-3 | Fire 단독으로 Burning 동등성과 처치 귀속 검증 | 실피해 0·사망 시 적용 차단, 재적용 성공/실패 전후 ExpiresAt·NextDamageAt·Source, 두 Pet의 DoT 처치와 보상 통지 기록 |
| M02-4 | Water·Ice 확대 및 운영 데이터 회귀 | Wet 50%·Frostbite 25% 저장값, Lightning·Wind 빈 항목 보존, 무기별 발동·미발동 및 잔여 PIE 결과 기록 |

**다른 PC에서 이어서 진행하는 순서**

1. Windows·VS 2022·UE 5.8.4 환경에서 저장소 루트의 `AGENTS.md`를 먼저 읽는다. 기준 브랜치는 `feat/pet-system`, P07 변경 전 커밋은 `7c7b6a55edd29df48a7abc22f120fcec881c6616`이다. 로컬 인계본을 받은 뒤 `git log --oneline 7c7b6a5..HEAD`와 `git diff --name-status 7c7b6a5..HEAD`로 구현·호출부·시험·이 문서가 모두 포함됐는지 확인한다. 인계 시점의 마지막 커밋은 작업 완료 보고의 해시와 대조한다.
2. `git status --short --untracked-files=all`로 별도 작업분을 확인한다. 특히 이번에 새로 추적한 `Source/BornToEndure/Combat/`, `Data/WeaponEffectTypes.h`·`Data/WeaponEffectDataAsset.h/.cpp`, `Tests/WeaponEffectTests.cpp`가 인계본에 있어야 한다(뒤 두 디렉터리는 런타임 모듈 기준). 로컬 커밋은 다른 PC로 별도 전달해야 한다.
3. 이전 검증은 §11의 RunId로 찾는다. 원본 로그 루트는 작업 PC의 `C:\Users\Public\Documents\ESTsoft\CreatorTemp\BornToEndure\P07`이다. M00 기준선은 `M00/20261130_220306_KST_7c7b6a5/P07_M00_Baseline.log`, M01-C는 `M01/20261201_005112_KST_7c7b6a5/P07_M01_Validation.log`다. 로그는 저장소 외부에 있으므로 원본 대조가 필요하면 해당 RunId 폴더를 별도로 전달한다.
4. 재검증 시 Editor를 닫고 UE 5.8.4 `BornToEndureEditor Win64 Development`를 빌드한다. 자동화 묶음은 `BornToEndure.Pet`(기존 17/17), C1~C3 개별 시험은 `BornToEndure.Pet.P07.` 아래 `WeaponPreparation`, `WeaponPreparedCommit`, `WeaponAttackLease`다. 재검증 결과는 새 RunId로 기록한다. 상점·레벨업 후 실전 전투 PIE는 별도 미검증 항목이다.
5. “이어서 진행하라”는 요청을 받으면 위의 재개 순서에 명시된 단계부터 시작한다. 실제 DA별 편집 계획과 복구 단위를 제시한 후 승인된 대상만 편집한다. Computer Use는 사용하지 않는다. 결과 로그에는 `[P07][M02]`, 세부 번호, RunId, 대상 DA, 예상값·실제값과 다음 재개 번호를 남긴다.

- [x] 기존 상태이상 DA를 재사용하는 `UStatusWeaponEffectDataAsset`과 공통 `ApplyStatus` Action을 M01-B2로 앞당겨 격리 검증. Executor가 발동을 판정하고 기존 컴포넌트에 Chance=1.0 전달. 운영 DA 이전과 Burning 동작은 M02.
- [x] M02-1에서 편집 전 운영 DA 5종의 저장값과 복구할 원본 버전을 확인했다. M00 원본값은 Fire→Burning 25%, Water→Wet 50%, Ice→Frostbite 25%, Lightning·Wind 상태 항목 0개이며 모두 편집 전 디스크 값과 일치했다.
- [x] M02-2에서 Fire의 신규 Binding 추가와 구형 항목 제거를 한 번에 저장했다. 디스크 재로드 후 Status DA·확률·BindingId·구형 항목 수가 계획과 일치했다.
- [x] Fire 검증 후 Water·Ice를 이전했다. 실피해 0·직격 처치에서 두 상태를 부착하지 않았으며, 이전 활성 세대에 대한 차단은 Fire 회귀에서 유지됐다.
- [x] Fire·Water·Ice의 무기와 상태이상으로부터 고정 `BindingId`를 발급해 에셋에 저장했다. 마이그레이션 재실행 후 ID·개수·패키지 해시를 비교해 중복과 재저장이 없음을 확인했다.
- [x] M02-3 Fire에서 구형·신규 상태 적용 경로의 0%·100% 결과가 일치하고, 운영 Fire의 25% 판정에서 실제 난수 소비가 한 번임을 확인했다.
- [x] 활성 Burning 재적용 전후의 상태 수·`ExpiresAt`·`NextDamageAt`·출처를 비교했다. 성공 시 상태 1개와 다음 피해 시각을 유지하면서 만료와 출처가 갱신됐다. 실패 시 기존 만료·주기·출처가 유지됐다.
- [x] 활성 기록과 상태 변경 통지로 신규 적용·갱신·거부를 구분하고, 같은 월드 프레임의 DoT 우선·재적용 우선 순서에서 피해 중복·누락 0을 확인했다.
- [x] Pet B의 갱신 성공 시 이후 DoT와 처치는 B, 실패 시 A로 귀속됐다. 적의 같은 활성 세대에 대해 EXP·골드가 한 번 지급됐고 재사용 뒤 추가 지급이 없었다. §14.5의 마지막 성공 적용자 귀속 정책을 Fire에서 검증했다.
- [x] Water·Ice의 `BindingId`·배열 개수·발동 조건을 대조했다. 사용자 PetTest PIE·ImGui 조작에서 Fire 시작 무기, Water 상점 구매, Ice 레벨업 지급과 세 무기의 실제 전투 결과를 확인했다.

**M02 Gate 통과:** 기존 무기의 상태이상 발동 확률·조건과 Burning 재적용 시 단일 상태·DoT 주기 유지 계약을 검증했다. 다음은 M03이며 레거시 필드 제거는 M04에서 검증 후 진행한다.

##### M03 — A 즉시 폭발·B 지속 장판·애셋 소유권

**진행 순서** — M02에서 검증한 적중 처리와 화상을 재사용한다. A 즉시 폭발로 범위 조회·공통 피격·디버그 표시를 먼저 검증하고, B 지속 장판에서 이를 재사용해 생성 상한·타이머·풀 반환을 검증한다.

**M03-A1 구현 및 자동화 완료** — 발사체 충돌점을 공통 피격 요청에 담는다. 실피해가 확정된 `OnDamageApplied`에서 공격당 한 번만 순간 폭발을 실행한다. 직격으로 적을 처치한 경우에도 저장한 충돌점에서 폭발한다. Enemy 채널 구체 조회, 선택적 WorldStatic Line Trace, 가까운 순서의 유효 대상 상한, 생존 대상 수평 넉백을 적용한다. 개발 토글 `p.BornToEndure.DebugWeaponEffectQueries 1`은 실제 조회의 주황 구체, 차단 검사의 선분과 차단점을 2초간 표시한다. 기본값은 0이다.

**M03-A1 검증** — UE 5.8.4 Editor 빌드·링크와 `BornToEndure.Pet` 20/20 통과. 격리 테스트에서 0%·실피해 0·좌표 누락 시 조회 0, 100%에서 공격당 조회 1, 직격 처치 후 인접 피해, 컴포넌트 중복 제거, 벽·범위 밖 제외, 대상 상한, 수평 300 cm/s 넉백, 하위 화상과 폭발 Actor 생성 0을 확인했다. 반경 1,000 cm의 동일 구성에서 디버그 OFF/ON 각 구체 조회 1회·벽 Trace 4회·유효 대상 3명·인접 적 HP 90을 확인했다. 기존 DataTable 구조체 진단 10종은 M02와 동일했다. 로그는 `CreatorTemp/BornToEndure/P07/M03/20261201_171408_KST_aafd63d/P07_M03_A1_Validation.log`에 기록했다.

**M03-A2 테스트 무기 연결 완료** — `DA_Weapon_Fire_Explosion_Test`는 기존 Fire 발사체를 사용하며 실피해 시 공격당 10%로 `DA_WeaponEffect_Explosion_Test`를 발동한다. 폭발 반경 500 cm, 피해 배율 1.0, 수평 넉백 300 cm/s, WorldStatic 차단을 적용한다. 폭발로 실피해를 받은 대상마다 기존 Burning을 20%로 판정한다. `NS_ExplosionGroundBig`과 임시 확인음 `MP5_Fire_Cue`를 무기 장착 준비에서 사전 로드하고, 폭발 시 충돌점에서 각각 한 번 재생하도록 연결했다.

**M03-A2 저장·검증** — `DT_WeaponItem`의 `Weapon_Test_Explosion`만 `bDebugOnly=true`로 설정했다. 기존 5행을 대조했으며 운영 Fire 및 Burning DA, 연출 원본, `PetTest` 맵 파일의 해시가 일치했다. UE 5.8.4 Editor 빌드·링크와 에셋 편집 전 Pet 자동화 20/20을 통과했다. 저장된 Data Asset 2개와 DataTable을 디스크에서 다시 읽었고 Data Validation 3/3, 미저장 패키지 0을 확인했다.

**PIE 재현 절차** — `PetTest`에서 PIE → Alt+Q → 게임 종합 디버그 → 게임 진행 → 게임 시작. 펫 아이템 테스트에서 대상 펫을 선택하고 무기 탭에서 `폭발 테스트 Fire`를 지급한다. 게임 콘솔에서 `p.BornToEndure.DebugWeaponEffectQueries 1`을 실행해 주황 구체와 벽 Trace를 켠다. 교전 중 폭발 연출과 임시 확인음, 범위 안팎의 피해 및 넉백, 화상, 벽 뒤 차단을 비교한다.

**M03-A2 마감 · 2026-12-01 KST** — 사용자가 `PetTest` PIE에서 폭발 발동, 적 피해 적용, 디버그 구체 표시를 확인했다. `Saved/Logs/BornToEndure.log`에서 테스트 무기 지급과 사전 로드 성공, 반경 500 cm 범위 조회 14회, 서로 다른 연쇄 ID 14개, 조회당 최대 10명 유효 적중을 대조했다. 예시 폭발에서 대상별 피해와 같은 타격 ID의 Burning 생성·갱신을 확인했다. 벽 뒤 차단과 넉백은 A1 격리 자동화에서 확인했다. PIE의 FX/SFX 개별 재생 횟수와 벽 뒤 차단·넉백은 별도 확인 기록이 없다. A2 연결·수동 검증을 마감하고 B 지속 장판을 다음 단계로 둔다.

**M03-B1 구현·자동화 완료 · 2026-12-02 KST** — 실피해 확정 후 충돌점 아래의 설치 바닥과 슬롯을 확인한 뒤 장판 생성 확률을 판정한다. Pet·효과별 3개, 월드 48개, 틱당 유효 대상 64명으로 제한한다. 장판은 생성 시점의 피해 스냅샷과 Lease를 보관한다. 각 공격은 독립 연쇄로 공통 Resolver를 호출한다. UE 5.8.4 Editor UHT·컴파일·링크와 `BornToEndure.Pet` 23/23이 통과했다. 생성 즉시 피해 0, 첫 틱부터 30번째 틱까지 공격, 자연 종료 및 중도 반환, 지연 프레임에서 누락 틱 일괄 실행 방지, 풀 재사용 100회, 독립 중첩, Burning 갱신 시 DoT 주기 유지, 실제 무기 교체와 Downed 후 장판 유지 및 회수 후 Lease 해제를 자동화에서 확인했다. 로그는 `Saved/Logs/P07_M03_B1_PetRegression.log`에 있다.

**M03-B2 저장·재조회 완료** — `DA_Weapon_Fire_Area_Test`는 기존 Fire 발사체를 사용하며 실피해 시 공격당 30%로 `DA_WeaponEffect_Fire_Area_Test`를 발동한다. 반경 500 cm, 피해 배율 1.0, 지속 시간 30초, 주기 1초로 저장했다. 대상별 Burning 20%에 기존 `DA_WeaponEffect_ApplyBurning`을, 지속 연출에 `NS_FireBarrier`를 연결했다. `DT_WeaponItem`에 `Weapon_Test_Fire_Area`를 `bDebugOnly=true`로 추가했다. 두 DA와 DataTable을 디스크에서 다시 로드해 Data Validation 3/3, 기존 6행의 무기 참조·ID·디버그 플래그 보존, 미저장 패키지 0을 확인했다. 운영 Fire, 상태·효과 Burning, 즉시 폭발 무기·효과, Niagara 원본, `PetTest`의 파일 해시가 작업 전과 일치했다. 편집 전 DataTable blob은 `6dc75d5`다.

**M03-B 작업 마감 및 잔여 인수** — 사용자 `PetTest` PIE 로그의 시험 무기 지급 1회, 장판 Actor 생성 3회, 풀 사용 참조 0을 대조했다. 발사체 직격과 DoT의 공격 ID를 제외해 장판 피해로 분류한 Fire 피해는 291건이며 동일 공격 ID에서 Burning 생성 16건·갱신 41건이 기록됐다. Lightning 교체 뒤에도 장판 피해 4건과 갱신 2건이 이어졌다. 한 사례에서 갱신 34ms 뒤 기존 DoT가 실행됐다. 로그는 `Saved/Logs/BornToEndure.log`에 있다. 디버그 토글 설정과 Niagara 컴파일 기록을 확인했다. 판정 원·FX의 실제 표시와 소멸, 장판별 30번째 틱·자연 회수 및 중첩 피해의 PIE 개별 대조, Unreal Insights 부하 측정은 미확인이다. 남은 M03 인수를 확인한 뒤 M04 참조 전수 검사부터 재개한다.

```mermaid
flowchart TD
    M02["현재 · M02 완료<br/>Fire / Water / Ice 상태이상 검증"] --> Hit["M03 · 기본 공격의 실제 피해 확정"]
    Hit --> A["A · 공격당 10% 즉시 폭발<br/>충돌 위치에서 한 번 조회"]
    Hit --> B["B · 설치 위치와 슬롯 확인 후 30%<br/>장판 Actor가 1~30초에 매초 조회"]
    A --> Q["실제 범위 조회<br/>중심과 반경을 같은 값으로 디버그 표시"]
    B --> Q
    Q --> Resolve["대상별 ResolveHit<br/>효과 DA의 화상 판정 재사용"]
```

**실제 충돌 검사 디버그 표시** — 개발용 토글로 켜며 기본값은 꺼짐이다. 범위 조회에 전달한 월드 중심과 반경(cm)을 그대로 사용해 폭발에는 3D 구체, 장판에는 구체 중심을 지나는 수평 단면 원을 표시한다. 장판 원은 3D 판정 구체의 단면이다. 장판 표시는 실제 설치 좌표에서 각 조회가 수행될 때 갱신한다. 바닥·벽 차단 Line Trace를 사용하는 경우 실제 시작점·끝점·충돌점을 별도 표시한다. 장식용 Niagara 스케일이나 표시 전용 반경을 판정값으로 사용하지 않는다. 표시를 켜도 충돌 검사 횟수와 피해 결과는 같아야 한다. 장판이 회수되면 새 표시 생성을 멈추고, 이미 그린 표시는 짧은 표시 시간 후 만료시킨다.

**테스트 에셋** — `/Game/Maps/PetTest`에서 `BP_BulletProjectile`, `BP_TestBaseEnemyCharacter`, `DA_WeaponEffect_ApplyBurning`을 재사용한다. 연출 후보는 폭발 `NS_ExplosionGroundBig`, 장판 `NS_FireBarrier`다. 반복 재생·회수 시 종료 및 실제 판정 구체·원과의 정합성은 Editor에서 확인한다. 신규 효과를 연결할 무기와 에셋의 정확한 편집 범위는 단계별 Change Plan에서 확정한다.

- [ ] A/B 디버그 표시: 조회에 사용한 중심·반경을 동일하게 재현하고, 적용한 경우 실제 Trace 선분 및 차단점을 표시한다. 경계 안팎 대상·벽 차단·토글 전후 피해 결과와 장판 회수 후 표시 만료를 확인한다.

- [x] A: 단일 대상 발사체 테스트 무기에 10% `PerAttack` 폭발과 하위 Burning을 연결했다. 순간 SphereOverlap과 Trace를 실행하며, 사용자가 PIE에서 폭발 피해와 디버그 구체를 확인했다. 넉백 및 폭발 Actor 생성 0은 A1 격리 자동화에서 확인했다.
- [ ] A: FX/SFX 각각 한 번 재생하도록 연결했다. PIE에서 채널별 실제 재생 횟수는 별도 확인 기록이 없다.
- [x] A: 대상별 새 AttackId, 같은 Root 기원, 폭발 전용 AttackSpec은 한 번 생성해 대상별 const 참조로 전달. 무기 효과 재상속 0. A1 C++ 및 격리 자동화 확인.
- [x] B: 생성 판정 전 Pet·효과별 3개와 월드 48개 상한 적용. 초기화 실패 및 풀 반환의 슬롯 회수 자동화 확인.
- [x] B: 단일 공격 타이머로 생성 즉시 피해 0과 30번째 공격 직후 회수의 순서를 자동화에서 확인. 장판별 자연 종료의 PIE 대조는 잔여.
- [x] B: 틱당 최대 64명, 틱 내부 중복 제거, 겹친 장판의 독립 피해를 자동화에서 확인.
- [x] B: 매 틱 독립 공격 ID와 연쇄 예산을 사용. Burning 대상의 새 추첨과 갱신 시 DoT 시각 보존을 자동화에서 확인.
- [x] B: 생성 당시 피해와 Lease 유지, 무기 교체·Downed 후 피해 및 회수 후 Lease 해제를 자동화에서 확인. 실제 FX 수명 확인은 잔여.
- [x] B: 상한 도달 시 새 장판 거부, 확률 추첨 생략, 기존 장판 보존을 자동화에서 확인. 상한별 실측은 잔여.
- [ ] ImGui PetTest: `AreaInstanceId`, TickIndex, 남은 초, 활성 슬롯, 최근 RNG 결과, Burning ExpireAt/NextDotTickAt 및 장판 겹침 수 표출.

**M03 인수 조건 — A와 B의 실행 증거를 각각 남긴다.**

- **A 즉시 폭발** — 기본 공격 한 번의 10% 판정에서 폭발 시 한 번 만든 Spec을 공유하고 대상마다 새 AttackId로 Resolver를 호출한다. 폭발 FX/SFX 각 1회, 폭발 Actor 0개, 화상 적용 후 추가 연쇄 0을 확인한다.
- **B 지속 장판** — 생성 시 피해 0, 정상 조건 t=1~30의 30회 공격, 겹친 장판의 독립 피해를 확인한다. 마지막 틱·중도 종료·풀 반환 각각에서 해당 장판의 슬롯·FX·Lease가 한 번 해제되는지 확인한다. 장판 수·틱당 대상 수·공간 쿼리 수와 실측 부하를 기록해 상한의 적정성을 판단한다.

##### M04 — 검증 후 레거시 제거·배포 준비

**현재 상태 (2026-12-02 KST)** — M04는 사용자 판정으로 통과했고 P07은 COMPLETED다. 다음 작업은 P08이다.

- [x] `DT_WeaponItem` 7개 행과 Asset Registry의 Weapon DA 7개를 대조했다. 미이관 항목 0, 신규·구형 중복 0, Lightning·Wind의 빈 배열 보존을 확인했다.
- [x] C++·테스트·저장 패키지에서 구형 참조를 조사했다. Blueprint 57개와 맵 17개를 검색했고, Level Blueprint가 존재하는 맵 1개를 포함해 대상 호출·변수 노드는 0건이었다. Weapon DA 네이티브 클래스 2종의 기본 구형 배열도 비어 있었다.
- [x] 제거 전 Pet 자동화와 Data Validation이 통과한 뒤 `OnDamageStatusEffects`와 레거시 적용 경로를 제거했다. `DA_Status_*`, 신규 `OnHitEffects`와 `EventEffects`, DT RowName 및 DA 경로는 보존했다. M04 에셋 편집과 저장은 0건이다.
- [x] UE 5.8.4 Editor 빌드·재시작, Blueprint 컴파일, DA 재조회, Data Validation, Pet 자동화 및 발사체·장판 풀 반복을 확인했다.
- [x] 현재까지의 PIE와 FX·실제 판정 범위를 사용자 판정으로 통과 처리한다. 추후 재검증은 아래 목록에서 추적한다.
- [ ] 배포 입력의 재현성과 복구 기준을 확인하고, 수동 결과까지 기록한 뒤 Gate를 판정한다.

**Weapon DA 대조** — 구형 원본 비교 기준은 `aafd63d`다. 아래 현재값은 교체 전후 Editor에서 읽었으며, 재시작 후 모든 Weapon DA에서 구형 반영 필드가 사라지고 신규 배열과 DT 참조가 유지됨을 확인했다.

| DT RowName | Weapon DA | 재조회한 효과 연결 |
|---|---|---|
| `Weapon_Fire_01` | `DA_Weapon_Fire_01` | `DA_WeaponEffect_ApplyBurning` → `DA_Status_Burning`, 25% |
| `Weapon_Water_01` | `DA_Weapon_Water_01` | `DA_WeaponEffect_ApplyWet` → `DA_Status_Wet`, 50% |
| `Weapon_Ice_01` | `DA_Weapon_Ice_01` | `DA_WeaponEffect_ApplyFrostbite` → `DA_Status_Frostbite`, 25% |
| `Weapon_Lightning_01` | `DA_Weapon_Lightning_01` | `OnHitEffects`와 `EventEffects` 빈 배열 |
| `Weapon_Wind_01` | `DA_Weapon_Wind_01` | `OnHitEffects`와 `EventEffects` 빈 배열 |
| `Weapon_Test_Explosion` | `DA_Weapon_Fire_Explosion_Test` | `DA_WeaponEffect_Explosion_Test` 10%, 폭발 자체의 `DA_WeaponEffect_ApplyBurning` 20% |
| `Weapon_Test_Fire_Area` | `DA_Weapon_Fire_Area_Test` | `DA_WeaponEffect_Fire_Area_Test` 30%, 장판 자체의 `DA_WeaponEffect_ApplyBurning` 20% |

Fire·Water·Ice의 Binding은 각각 `DA_Weapon_Fire_01_ApplyBurning`, `DA_Weapon_Water_01_ApplyWet`, `DA_Weapon_Ice_01_ApplyFrostbite`다. 세 Binding의 트리거는 `OnDamageApplied`, 범위는 `PerHitTarget`, 쿨다운은 0초다. 폭발과 장판은 각각 자기 Effect DA의 자식 Binding을 사용한다.

**반영 파일과 책임**

| 파일 | M04 변경 목적 |
|---|---|
| `PetWeaponItemDataAsset.h`, `WeaponEffectDataAsset.cpp` | 구형 UPROPERTY와 `FWeaponStatusApplication` 제거. 이관 전용 중복 검사를 정리하고 신규 Binding 검증 보존 |
| `BaseWeapon.h`, `BaseWeapon.cpp`, `PetCombatComponent.cpp` | 장착 시 구형 배열 해석·캐시·getter와 공격 스냅샷 주입 제거 |
| `CombatDamageEvent.h`, `CombatStatusEffectTypes.h` | 피해 문맥의 `StatusEffects` 배열과 `FCombatStatusApplication` 제거 |
| `BaseEnemyCharacter.h`, `BaseEnemyCharacter.cpp`, `PetCompanionCharacter.cpp` | 두 피격 클래스의 구형 적용 루프 제거. 적은 신규 효과로부터 확정된 상태 정의를 전달. 헤더는 `FCombatStatusEffectSpec` 전방 선언으로 의존성 명시 |
| `CombatStatusEffectComponent.h`, `CombatStatusEffectComponent.cpp` | `TryApplyStatus`가 상태 정의를 직접 받음. 확률 판정은 Executor에서 수행. 컴포넌트는 중첩·갱신·주기 피해·만료 처리 |
| `BaseProjectile.cpp`, `WeaponEffectExecutor.cpp`, `WeaponAreaActor.cpp` | 발사체의 구형 배열 집계 로그와 폭발·장판의 구형 배열 초기화 제거 |
| `LegacyFireWeaponFixture.h`, `WeaponEquipTestFixture.h` | 구형 상태 주입 Fixture 삭제. 테스트용 DT에 효과 없는 메모리 무기 사본을 연결하는 Fixture 추가 |
| `PetLifecycleTests.cpp`, `PetItemStatTests.cpp`, `PetDamageTests.cpp`, `PetHealthTests.cpp`, `PetSynergyTests.cpp` | 동기 장착 Fixture 교체. 발사체 풀 테스트의 구형 필드 단언 정리 |
| `PetStatusEffectTests.cpp`, `WeaponEffectTests.cpp` | 적 상태이상은 신규 Resolver로 검증. Pet은 테스트에서 상태를 직접 부착한 뒤 실제 `TakeDamage`로 Downed를 일으켜 둔화·정리를 검증. 화상 경계값·무기 교체·폭발 효과 분리·장판 수명 회귀 유지 |
| `PetSystemRework.md` | 검증 결과·미완료 항목·재개 지점 기록 |

```mermaid
flowchart TD
    A["DT_WeaponItem → Weapon DA와 Effect DA"] --> B["UPetCombatComponent::BuildAttackInfo"]
    B --> C["ABaseProjectile::OnProjectileHit"]
    C --> D["FCombatHitResolver::ResolveHit"]
    D --> E["FWeaponEffectExecutor::HandleResolvedHit"]
    E -->|"상태 발동 확정"| F["ABaseEnemyCharacter::TryApplyWeaponStatus"]
    F --> G["UCombatStatusEffectComponent::TryApplyStatus"]
    E -->|"폭발·장판"| H["자체 OnHitEffects로 자식 공격 구성"]
    H --> D
```

검증 흐름은 **참조 검사 → DA 이관 대조 → 제거 전 회귀 → 레거시 제거 → 제거 후 회귀** 순으로 진행했다. 런타임에서는 Weapon DA의 Binding이 발사 시 공격 스냅샷에 들어간다. 적중 결과를 받은 Executor가 발동을 판정하고 기존 `DA_Status_*`에서 읽은 상태 정의를 적에게 전달한다. 상태이상 컴포넌트는 부착 이후의 피해 주기와 수명을 관리한다.

**확인된 결과**

| 검증 | 실행 결과 |
|---|---|
| 제거 전 기준선 | Data Validation 18/18, Pet 자동화 23/23. 화상 구형·신규 모두 0%에서 상태 0개, 100%에서 상태 1개. 첫 DoT 1초, 만료 5초, 테스트의 누적 귀속 피해 24로 일치 |
| UE 5.8.4 Editor 빌드 | `BornToEndureEditor Win64 Development` UHT·컴파일·링크 성공 |
| Editor 재시작·Blueprint | 새 Editor에서 Weapon DA 7개와 `DT_WeaponItem`을 재조회. 관련 Blueprint 컴파일 17/17, 오류·경고 0, 미저장 패키지 0 |
| 제거 후 Data Validation | Weapon DA 7개, Effect DA 5개, 상태 DA 6개 합계 18/18. 오류·경고·스킵 0 |
| 제거 후 Pet 자동화 | `BornToEndure.Pet` 23/23. 실패·미실행 0이며 19건에 경고가 기록됨. Fire 0%·100%의 RNG 소비 0, 25% 경로의 단일 판정, 면역·실피해 0·처치·DoT 귀속 회귀 통과 |
| 풀 재사용 | `BornToEndure.Pet.P03.ProjectilePool` 100회 실행·100회 통과. `WeaponAreaLifecycle`의 장판 100회 재사용 루프도 통과. 적의 이전 활성 세대 차단은 Pet 자동화에서 확인 |
| PIE 착수 | `MainLobby`에서 PIE 인스턴스 1개 시작 확인. Pet 선택 이후 실제 레벨 왕복 및 플레이 결과는 미확정 |

빌드·자동화 근거는 Windows 임시 폴더 `C:/Users/kmn27/AppData/Local/Temp` 아래에 있다.

| 증거 | 상대 경로 |
|---|---|
| 제거 전 자동화와 구형·신규 비교 | `BornToEndure_M04_Pre_1796148900531/Report/index.json`, 같은 폴더의 `Automation.log` |
| Editor 빌드 | `BornToEndure_M04_Build_1796149354798/EditorBuild.log` |
| 제거 후 Pet 자동화 | `BornToEndure_M04_Post_1796149496441/Pet/Report/index.json` |
| 발사체 반복 | `BornToEndure_M04_Post_1796149496441/ProjectilePool100/Report/index.json`, 같은 폴더의 `Automation.log` |

**PIE 결과 및 추후 재검증**

2026-12-02 KST 17:07~17:26의 `Saved/Logs/BornToEndure.log`를 대조했다. 현재까지의 테스트와 폭발·장판 FX 및 실제 판정 범위는 사용자 판정으로 통과 처리했다.

- 로비 복귀 2회와 PetTest 진입 3회를 확인했다. 각 진입의 Pet 등록과 시작 Fire 무기 지급은 각 1회였다. 복귀 시 Pet 목록·무기·공격 타이머·대상·구독 및 해당 풀 잔류 0을 확인했다.
- 동상 적용 시 240 cm/s, 자연 만료 후 300 cm/s 복원을 확인했다. Lightning·Wind 장착 구간의 상태이상 생성·갱신은 0건이었다.
- 폭발 반경 조회 4회, 장판 생성·풀 재사용, Pet 제거 후 화상 주기 피해 및 PIE 종료 시 장판 풀 참조 0을 확인했다.
- Ice 50골드와 Water 40골드 구매·차감을 각각 1회 확인했다. 이전 세션에서 레벨업 보상 커밋 5건, 별도 세션에서 Pet 2마리의 Downed·AI 정지 및 제거를 확인했다.
- 추후 UIOnly 포커스 오류와 PetTest 재진입 시 DA_TestEnemyHitSound·DA_TestEnemyHitNiagara 사전 로드 실패를 재현한다.

아래 조건 중 추가 증거가 필요한 항목은 추후 재검증한다.

| 순서 | 상태 | 테스트와 합격 조건 |
|---|---|---|
| 1 | 추후 재검증 | **PIE 및 레벨 왕복.** `MainLobby`에서 Pet 선택 → `PetTest` → 로비 복귀 → 재진입. 시작 무기 지급·Pet 등록은 각 1회. 이전 월드 Pet·탄·장판·타이머·활성 슬롯·지연 콜백 잔류 0 |
| 2 | 추후 재검증 | **운영 무기와 상태이상.** Fire 화상, Water 젖음, Ice 동상과 둔화 복원, Lightning·Wind 상태 미부착 확인. 면역·실피해 0·직격 처치에서는 상태 미부착 |
| 3 | 추후 재검증 | **폭발·장판 실전.** 폭발의 자체 효과와 FX 확인. 장판은 통제된 시간 조건에서 t0 피해 0, t1 첫 피해, t30 30번째 후 회수, t31 피해 0. 중첩 장판은 독립 타격하고 Burning 갱신은 활성 상태 1개와 기존 DoT 시각 유지 |
| 4 | 추후 재검증 | **무기 교체·상점·레벨업 보상.** 교체 전 탄·장판은 발사 때 효과를 유지하고 교체 후 공격은 새 효과를 사용. 준비 실패 시 이전 무기 유지. 구매는 지급·골드 차감 각 1회, 레벨업 보상은 지급 1회·골드 차감 0 |
| 5 | 추후 재검증 | **P01~P06 플레이 회귀 및 종료 정리.** Pet 생성·해제, 장착 스탯, 피해·Downed, EXP·골드 보상 1회, 시너지 발동·철회를 확인. PIE 종료 후 상태·구독·풀 사용 참조 및 미저장 패키지 잔류 0 |

**복구 및 배포 기준** — M04 작업 브랜치는 `feat/pet-system`, Git 기준은 `9b067b850f40426279daa8c98ab075fed34789f9`다. 작업 시작 시 기존 미커밋 변경이 있었으므로 기준 커밋만으로 작업 직전 상태 전체를 되돌릴 수 없다. 작업 당시 임시 복구 사본의 기록과 원본 대조는 같은 프로세스에서 성공했으나 후속 프로세스에서 해당 폴더를 열 수 없었다. 배포 전 접근 가능한 복구본과 실제 배포 입력을 확보해야 한다. `BornToEndure.uproject`는 로컬에 존재하고 Git 인덱스에는 삭제가 스테이징되어 있어 배포 재현성 확인도 남아 있다.

**M04 Gate — 통과.** 사용자 판정으로 P07을 완료 처리했다. 남은 세부 조건은 추후 재검증한다. Win64 Shipping 패키징·실행은 M04 검증 범위에서 제외한다. E 액티브 교체는 P08에서 인수한다.

---

#### 19. 최종 QA 승인 기준·위험 등록부·보류 항목

##### 19.1 기능 검증 테스트 매트릭스

| ID | 테스트 방식 | 입력·상황 | **합격 조건** |
|---|---|---|---|
| WFX-001 | Data Validation | `Weapon→Explosion→Burning` 정상·Burning 공유·순환 DA | 정상 DAG 통과, 순환 실패, 공유 말단 허용 |
| WFX-002 | Async/Functional | 최초 A 폭발, 하위 Burning/FX 미사전 로드 조건 | 장착 준비 단계에서 모두 해소, 타격 경로 동기 로드 0 |
| WFX-003 | Lifecycle/PIE | 무기 교체 후 30초 장판 잔존 | 장판 및 화상/FX 정상, 마지막 이용자 종료 때 Lease 해제 |
| WFX-004 | Automation | Weapon OnHitEffects에 OnEquip 넣기 | Validator 실패. EventEffects의 BeforeDamage는 통과 |
| WFX-005 | Automation | `PerAttack` 성공/실패 고정 시드·3발 멀티샷 | 루트 Scope당 추첨 1회, 실패 후 재추첨 0 |
| WFX-006 | Automation | 동일 EffectDA를 별도 Binding 두 개가 공유 | BindingId가 다르면 독립 확률 추첨 |
| WFX-007 | Automation/Profiler | 폭발 범위 대상 1명→64명 | HitRequest는 N개, 큰 `AttackSpec.OnHitEffects` 값 복사는 대상마다 발생하지 않음 |
| WFX-008 | Automation | E +30% Fire, 기존 +20%, H Normal/Boss | Fire Bonus 합계 +50%, H는 방어·저항 전 각각 ×3/×0.5 |
| WFX-009 | Automation | 죽음과 풀 반환이 같은 피해 호출에서 일어남 | 결과 스냅샷은 이전 세대 참조, 사망·보상 1회, 이전 참조 재사용 0 |
| WFX-010 | Functional | A 10% 폭발을 강제 발동 | 순간 SphereOverlap·넉백·FX 1회; 폭발 게임플레이 Actor 0; 폭발 피격만 Burning 검사 |
| WFX-011 | Time-control Functional | B장판 정상 30초 수명 | t0 피해 0, t1 첫 공격, t30 30번째 후 종료, t31 공격 0 |
| WFX-012 | Functional | 동일 대상에 B 장판 3개 동시 중첩 | 각 장판의 직접 피해 1회씩, 다른 장판과 대상 중복 제거 0 |
| WFX-013 | Automation·RNG 강제 | 대상이 이미 Burning, 각 장판 틱의 확률 강제 성공 | 매 틱 `RefreshedExisting`, ExpireAt는 최신 성공 시점 + Duration, 활성 Burning 1개 |
| WFX-014 | Automation·RNG 강제 | 활성 Burning에서 실패/성공 교차 | 실패 시 상태 수명 변화 없음, 성공 시 수명 갱신, `NextDotTickAt` 불변 |
| WFX-015 | Automation | 20% 장판 두 개가 동일 대상/틱에 공격 | 정확히 **2회 독립 RNG 호출**; 성공 시 신규 DoT Timer 증식 0 |
| WFX-016 | Automation | B 장판의 30% 생성 효과와 20% 화상 효과 | 각 위치에서 1회씩만 RNG, 화상 성공이 장판 추가 생성하지 않음 |
| WFX-017 | Functional | Pet+Effect 3개 및 월드 48개 상한 도달 | 신규 장판 0개, 기존 장판 수명·피해 유지, 카운터 정상 |
| WFX-018 | Lifecycle/Pooling | Actor·발사체 재사용 100회 | `AreaInstanceId`, Timer, Proc 캐시, TargetGeneration, FX·Lease 및 상한 슬롯 초기화. M04에서 `WeaponAreaLifecycle` 장판 100회와 `ProjectilePool` 100회 실행 통과. 실전 전환·종료 정리는 §18 M04에서 인수 |
| WFX-019 | Automation | CascadeDepth/Spec/HitBudget 중 하나 초과 | 추가 파생만 생략, 원본 피해·보상 정상, 로그에 초과 원인 기록 |
| WFX-020 | Automation | D 8-Hop 단일 Chain Action | 깊이 4 안전값이 정상 8-Hop을 잘못 차단하지 않음 |
| WFX-021 | Functional/PIE | B 화상 DoT와 AreaTick가 같은 프레임 실행 | 화상 Timer Reset 0, DoT 피해 중복·기아 0, AreaTick가 원본 무기 효과를 상속하지 않음 |
| WFX-022 | Regression | 상태이상 0%/100%/중첩/면역·실피해 조건 | 제거 전 `FireBurningMigration`에서 구형·신규 결과 일치. 제거 후 신규 0%·100%, 25% 단일 추첨 및 `Pet.StatusEffects`·운영 무기 회귀 통과. 근거는 §18 M04 |
| WFX-023 | Unreal Insights | 1/10/48개 장판 및 10/30/64대상 | 활성 슬롯·Overlap/초·HitResolver 호출 수·GameThread 시간 측정. 최종 상한 조정 근거 제출 |

**확률 테스트의 원칙:** 통계적 표본만으로 정확한 RNG 호출 횟수를 입증하지 않는다. 0%/100%·`FRandomStream` 고정 시드·테스트용 결정론적 RNG 주입/호출 횟수 계측을 병행한다. **이미 Burning인 대상에서도 실제 RNG 호출이 다시 발생했는지**를 반드시 별도로 검사한다. 개발용 `ForceProc`는 출시 빌드에서 비활성화한다.

##### 19.2 최종 위험과 대응

| 위험 | 발생 메커니즘 | 계획상 대응 | 남은 판단 |
|---|---|---|---|
| 첫 적중 시 히치 | 하위 soft 참조 미로드 | 전체 그래프 사전 로드·Hit 시 SyncLoad 금지 | 대상 플랫폼 메모리 예산 |
| DA·Spec 가변 상태 혼재 | 멀티샷·풀링 중 Proc 상태 복제 | 별도 Root ProcState 공유, 성공/실패 캐시·정리 | 구현 클래스/맵 위치 |
| Spec 배열 복사 폭증 | AoE 대상당 `TArray` 값 복사 | 공격 Spec은 한 번, 대상은 const 참조 | 측정 전 공유 불변 집합 도입 안 함 |
| Trigger 위치 오류 | 배열/Trigger 이중 분류 | 배열별 허용 Trigger 검증 | 없음 |
| E/H 배율 오류 | 스탯·치명타·방어 전후 경계 모호 | 단계별 파이프라인과 Golden Test | 현행 코드의 수식/계산 위치 대조 |
| 장판 상한 초과·카운터 누수 | 풀·월드 종료 시 이중 반납/누락 | 예약 토큰+Generation 대조, 종료 1회 | 초기 상한 3/48 프로파일링 |
| 장판 중첩 피해 급증 | 독립 장판 여러 개가 같은 적 타격 | **기획 의도대로 허용**하고 개수·대상 상한으로 관리 | 밸런스 테스트 |
| 화상 갱신 시 DoT 기아 | 매 1초 재적용에서 NextTick 리셋 | `ExpireAt`만 갱신, DoT Timer 유지 | 기존 컴포넌트와의 충돌 여부 |
| 화상 DoT 인스턴스 폭증 | 이미 화상인 적에 새 Timer/객체 누적 | 대상+Burning 태그 단일 상태, 신규/갱신 구분 | 다른 Pet의 기여 귀속 정책 확인 |
| AoE와 무기 방식 부적합 | 근접·빔에 폭발 Binding 재사용 | **이번 개정에서 자동 차단하지 않음. 콘텐츠 검수로 관리** | 개선안 6 추후 별도 검토 |
| 긴 수명 Root 예산 조기 소진 | 30초 장판을 원본 루트의 즉시 연쇄 예산에 누적 | 장판 매 틱 새 Cascade/Proc Scope | 없음 |

##### 19.3 명확하게 이번 버전에서 미구현·보류할 것

1. **개선안 6 전체:** AoE 중복 발동 정책 변경, 무기 공격 방식 허용 리스트, 호환성 검증, 전 무기 공통 `PerAttack` 강제.
2. `ABaseWeapon::Attack()`이라는 단 하나의 신규 진입점 강제, 현행 `OnAttack()` 대규모 이름/흐름 교체.
3. GAS·모든 효과 Actor화·범용 Effect Graph 에디터·불필요한 전역 Subsystem 신설.
4. Spec의 무조건적 POD화/DA 포인터만 저장/모든 Binding을 C++ 공유 포인터로 바꾸는 성능 선행 최적화.
5. 장판 병합·중첩 피해 상쇄·기존 장판 강제 교체·생성 직후 t=0 타격.
6. 화상 재적용 성공 때마다 새 독립 DoT Timer 또는 무한 스택을 생성하는 정책.

##### 19.4 문서가 확정하는 사실과 실제 구현 전 확인할 값

**확정:** 동일 적중 효과 데이터 타입, 자식 공격의 자기 `OnHitEffects`, 모든 타격의 공통 AttackSpec/Resolver, 공격 방식과 효과의 분리, A Actor 없는 폭발, B Actor 장판/30초/1초 후 최초 공격/독립 중첩/화상 매 틱 새 추첨/성공 시 지속 시간 갱신/독립 Burning 무제한 인스턴스 금지, 개선안 6 보류.

**권장 기본안:** 장판 Pet·Effect별 3개·월드 48개·틱 최대 대상 64, Cascade 깊이 4·파생 Spec 32·Hit 요청 128, 상한 도달 신규 장판 거부, E FireBonus 가산, 화상 DoT Timer 유지 및 마지막 성공 적용자에게 향후 DoT 귀속.

**현재 코드에서 확인한 화상 처리** — UCombatStatusEffectComponent::TryApplyStatus는 활성 상태를 태그로 찾고 신규 레코드에서만 NextDamageAt을 초기화한다. 갱신 성공 시 Source와 ExpiresAt을 갱신한다. ProcessDueEffects는 만료와 주기 피해의 다음 예정 시각을 사용한다. 새 Binding 경유 시 같은 프레임 처리와 다른 Pet의 갱신 후 실제 처치 보상은 M02 검증 대상이다.

**추가 확인 대상** — M02에서 운영 DA 저장값·실제 발동 조건·DoT 귀속을 대조한다. M03에서 장판 20% 기획값과 신규 데이터, 반경·Niagara/Sound ID·월드 슬롯 소유권, 대표 적·Pet 수와 목표 하드웨어 부하를 확인한다. H/E 실무기의 피해 보정과 수신 측 방어·저항·치명타 계산 순서는 해당 실무기 사례에서 확인한다.

##### 19.5 최종 인수 조건

1. **기획 정합성:** 본문의 데이터 필드·배열·확률 정책·타이밍·흐름도 간 상충하는 규칙이 없음. 개선안 6을 어느 장에서도 신규 필수 구현으로 요구하지 않음.
2. **데이터·코드 계약:** Weapon DA/Effect DA 모두 `TArray<FWeaponEffectBinding> OnHitEffects`를 사용하고 모든 피격이 `FCombatAttackSpec → FCombatHitResolver → FCombatHitResult → EffectExecutor`를 통과함. 피격 Actor는 무기별 효과 DA를 해석하지 않음.
3. **안정성:** 순환/누락 참조 검증, 장착 준비 전체 프리로드, 진행 중 Asset Lease, 실패/풀 세대/사망 결과 캡처, Cascade 및 장판 상한 포함.
4. **사례별 인수:** P07의 A는 단일 적 발사체 → 10% 즉시 폭발 → 폭발 적중 화상 → 종료, B는 30% 장판 → t=1..30 독립 타격 → 매 틱 20% 화상 판정 → 동일 DoT 주기 유지 → 회수로 확인한다. H의 Normal ×3/Boss ×0.5는 방어 전 배율의 실무기 검증 항목이다. E의 장착 Fire +30%와 Fire 시너지 5/Pet Fire 특화 조건에 따른 “불의 화신” 교체·복원은 P08 사례 E에서 인수한다.
5. **마이그레이션 실행성:** M00 기준선→M01 계약·안정성→M02 상태이상 이관→M03 A/B 사례→M04 레거시 제거의 각 검증 Gate와 복구 지점이 명시되고 해당 테스트가 실제 구현 완료 후 통과함.

**현재 판정** — P07은 COMPLETED다. 다음 작업은 P08 고유 액티브와 시너지·무기 스킬 교체다.

### P08 — AI 고유 액티브·무기 및 시너지 교체

**목적·상태** — Pet당 고유 스킬 한 슬롯, AI 자동 사용, 안정 쿨타임·취소. 기능, 선행 P06 및 P07 공통 효과 계약, COMPLETED.

**기존 → 목표** — 기본타와 별도인 스킬 정의를 Pet DA에 두고, BT가 적·아군 적합성을 판단하며 Combat이 시전 결정·실행한다. 기존 Fire/Poison 단계와 E 무기 후보를 같은 resolver에서 평가한다. 스킬을 변경해도 활성 슬롯 `ReadyAt`을 유지한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| ADD | `S/Data/PetActiveSkillDataAsset.h` | `UPetActiveSkillDataAsset` | 피해/회복/버프/상태 스킬 데이터와 순수 검증 | Pet 고유 정의 재사용 |
| MODIFY | `S/Data/PetBaseDataAsset.h`, `S/Data/PetSynergyDataAsset.h`, `S/Component/PetItemComponent.{h,cpp}` | `DefaultActiveSkill`, SpecialtyElementTag, 원본 자격, 승자 override/Pet trait | 유효 스킬 결정, 강화·교체 해제 | 업그레이드와 복구 |
| MODIFY | `S/Component/PetItemComponent.{h,cpp}`, `S/Component/PetStatComponent.{h,cpp}` | E의 EventEffects와 장착 무기 InstanceId Source | 화염 보너스 등록·회수와 스킬 후보 재평가 | 장착 수명과 스킬 슬롯을 연결 |
| MODIFY | `S/Character/Pet/PetCompanionCharacter.{h,cpp}`, `S/Component/PetCombatComponent.{h,cpp}` | 초기 정의, `CanUseActiveSkill`, `TryUseActiveSkill`, cast/cooldown/취소 및 알림 | 실행 책임·세대·Downed·전술 guard | AI 중복 실행 방지 |
| ADD | `S/AI/Pet/BTService_PetActiveSkill.{h,cpp}` | `TickNode`, 아군/적 후보 평가 | 사용 기회와 후보만 선택 | BT 선택과 실행 분리 |
| MODIFY | `/Game/AI/Pet/BT_Pet`, `/Game/Data/Pets/DA_Pet_Test_01`, `DA_Pet_Test_02` | root service·기본 스킬 참조 | 자동 평가 및 초기 콘텐츠 | 두 Pet의 차이 확인 |
| ADD | 스킬 DA 및 Fire 5/10·Poison 5 예시 tier DA | 내용 및 패키지명은 단계 승인 시 지정 | Fireball/상위 2종, AoE Heal→Poison, Lightning/광역 버프 픽스처 | 확정 디자인 표현력 검증 |

**C++ 명세** — 신규 `UDataAsset`의 `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)`에 `FName SkillId`, 실행 enum(DirectDamage/AreaDamage/AreaHeal/AreaBuff), 범위/반경 cm, `float CastSeconds`, `CooldownSeconds`, magnitude, single Element, 상태/버프 payload, 아군 HP threshold. 기본 skill은 Pet DA의 nullable soft reference. 예시별 유형으로 단일 적 Fireball, 범위 전격, 범위 아군 회복 및 버프, 범위 독 피해/상태. Lightning 예시는 피해 baseline Normal과 VFX로 표현하거나 신규 Lightning 저항 속성 확장 승인 뒤 사용한다. 시너지 DA는 조건 `PetRowName`/기본 SkillId, 대체 soft reference 또는 승인 필드 강화(사거리·배율), `SupportTargetPolicy` 등 Pet 고유 특성 override. 후보 판단은 활성 티어/선순위. 준비된 대상 스킬 DA를 `UPROPERTY(Transient)`로 소유. 로드 실패의 안전 기본은 정상 기존 skill; 결과가 늦으면 cast 중 snapshot을 보존한다.

Combat public native `bool CanUseActiveSkill(const FCombatTargetRef& Target) const`, `bool TryUseActiveSkill(const FCombatTargetRef& Target)`, `void CancelActiveSkill()`, `float GetActiveSkillCooldownRemaining() const`. private `double ActiveSkillReadyAt=0.0`, `FTimerHandle ActiveSkillCastTimer`, `uint32 ActiveSkillCastGeneration=0`, cast 중 strong definition 및 value payload. `OnActiveSkillChanged(FName)`, `OnActiveSkillCastChanged(FName,bool)`. Try 시작 시 cooldown/준비/Alive/전술/범위/적·아군 검사 후 cast를 승인하고 ReadyAt 설정. 성공 cast 완료 직전 대상·대상 세대·전술 다시 검사. 취소/시너지 변경 후 ReadyAt 보존. 시전 중 기본 타이머 발사를 멈추고 끝나면 같은 조건 검증 후 재개. 지원 스킬은 Manager 소유의 Alive 아군을 우선 사용하고 Player 회복 계약이 없으면 Pet만 지원한다. AoE 제한·PC/Pet 팀·사거리·HP 검증은 Combat에서 반복. Pet 특성의 선택 입력을 support evaluator에 반영한다. 신규 공격 스킬의 피격은 P07 공통 계약을 사용한다. DoT는 P05의 피해·수명 규칙을 재사용하고 적중 효과 목록을 비운다. 새 모듈 없음.

**에디터 명세** — BT의 root 기존 Radar 다음에 전용 Service를 배치하고 간격/필수 키를 읽어 설정. 읽기 분석은 UE-MCP로 가능, Behavior Tree Editor 수동 연결·저장. DA 참조는 임의 추정 없이 실제 이름/필드를 Change Plan으로 승인. Skill Cast 시각 동기화는 P11. 클립이 없어도 C++ timing으로 P08 검증.

**절차** — ① 스킬 DA와 전술-neutral 유효 스킬 슬롯/시전 상태를 추가한다. ② 시너지 tier resolver를 활성 스킬에 연결한다. ③ 서비스와 BT 설정, 테스트 스킬 DA 및 기본 Pet 참조를 준비한다. ④ 교체·취소·팀·시전 중 입력 경계를 검증한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| AI 자동 사용 | Editor Build, BT 저장 readback, PIE, 적/아군 fixture | 사거리 밖/안, 쿨다운, 체력 부족·가득, 기본타 중 시전 | 유효 상황에서만 자동 사용 1회. 기본타 타이머, heal/buff/area 팀 보호. |
| 시너지·무기 교체 | 자동화 + PIE, Fire 4/5/10, Poison 5 힐 Pet, E 장착 Pet | 시전·쿨타임 중 tier 승강, E 장착·해제, Fire 특화 여부, 복수 override 후보 비교 | 유효 후보 한 개 선택과 해제 복원, 장착 Source만 회수, 진행 cast snapshot 및 ReadyAt 보존. |
| 취소 및 수명 | PIE, cast 중 Downed/제거/타깃 반환, 정상 재시전 | 각 사건 뒤 원래 실행 시간 경과 | 구 피해/회복/버프 없음, 새 활성 대상/쿨다운 일관. |

**위험·복구** — BT 서비스 순서 또는 실패 시 기본타 동작을 관측한다. P08 클래스·asset refs·BT Service 한 덩어리 복구, P05/P06 smoke. **완료** — 자동 사용과 교체·취소·쿨타임·기존 AI 회귀가 검증됨.

#### P08 완료 기록 — 2026-12-05 KST

- **구현 및 에셋.** 펫별 액티브 슬롯과 AI 자동 시전, 시전 취소, 스킬 교체 시 슬롯 쿨다운 유지, Fire·Poison 시너지 및 E 무기 연동을 구현했다. `APetSkillProjectile`은 스킬 DA의 Niagara·사운드를 싣고 비행하고 공통 적중 경로로 스킬 피해·효과를 적용한다. `DA_Skill_TestPoisonBurst`는 직접 피해가 적용된 대상에게 `DA_WeaponEffect_ApplyPoisoned`를 통해 기존 `DA_Status_Poisoned`를 부여한다.
- **HealingField 수정.** `T2-P08.bvlog`에서 스킬 준비와 쿨다운은 정상이고 `Pet_02`의 Actor Owner가 AI Controller라서 플레이어의 펫 관리 목록을 찾지 못했음을 확인했다. 시전 검사와 장판 회복 틱 모두 `GetFollowPawn()`을 통해 같은 플레이어의 관리 목록을 조회한다. `BT_Pet`의 첫 Selector에는 `Pet Radar` 뒤에 `Pet Active Skill` 서비스 1개가 있으며 `TargetEnemy`와 `bIsTooFar`를 사용함을 Editor 조회로 확인했다. `DT_StatItem`의 `Stat_Health_01`에서 `Item.Synergy.PoisonSet` 지급 태그를 확인했다.
- **빌드 및 도구 검증.** PowerShot 전용 발사체 추가 후 UE 5.8.4 `BornToEndureEditor Win64 Development` UHT·UBT·링크와 Editor 재실행을 확인했다. 관련 Data Validation 5/5 및 `BornToEndure.Pet.ActiveSkill.Definition` 1/1이 통과했다. HealingField 진단과 회복 대상 수정은 이후 Live Coding으로 각각 적용했다. 최초 P08의 Data Validation 7/7·6/6 및 명령행 Pet 자동화 22/24 기록은 이전 실행 결과다.
- **기존 회귀 추적.** `FireBurningMigration`은 틱당 고정 피해 5를 기대하지만 현재 화상 DA는 최대 체력 비례로 설정되어 있다. `OperatingWeaponStatusMigration`은 Wind 적중 효과 0개를 기대하지만 현재 Wind DA에는 Plague 30% 바인딩이 있다. 두 실패의 기준 브랜치 재실행 및 기대값 갱신은 별도 추적한다.

| 사용자 PIE | 확인한 동작 |
|---|---|
| T1 시너지와 슬롯 | Fire 5 스턴, Fire 4 이하 기본 스킬 복원, 교체 전 쿨다운 유지, Fire 10의 적중 효과 확률 보정, Fire 5와 E 무기의 화염 장판 FX, Poison 5의 스킬 교체·광역 피해 |
| T2 PowerShot·PoisonBurst | 전용 발사체의 발사·명중·반복 사용과 Downed 후 신규 시전 차단. PoisonBurst에 맞은 적의 중독 부착과 주기 피해 |
| T3 HealingField | `Pet_02` 단독 부상과 동료 `Pet_01` 부상에 각각 자동 시전·회복. 장판 활성 중 `Pet_02` 제거·Downed 시 회복 장판 소멸 |
| 최종 사용자 확인 | Fire 5를 유지한 채 E 무기만 해제하면 화염 보너스 30%p와 `FireIncarnate` 교체가 원복됨. 장판 생성 후 펫 제거 시 후속 피해·회복이 적용되지 않음 |

**인수 판정** — 사용자 테스트 마무리 확인에 따라 P08을 완료 처리했다. 시전 도중 원본 또는 타깃이 사라지는 조건은 장판 생성 후 제거 확인과 별도로 기록하며, 별도 재현 결과는 없다. 다음 단계는 P09 개별·전체 전술이다.

#### P08 사례 E

**E의 두 효과는 서로 다른 실행 규칙**이다.

1. 상시 패시브: E 장착 성공 시 `FireDamageBonus`에 `Additive +0.30` 수정자를 **E 무기 InstanceId를 SourceId로** 등록한다. 교체·해제 시 정확히 같은 Source만 제거한다.
2. 조건부 스킬: `Fire` 시너지 **5개 이상**이고 `UPetBaseDataAsset.SpecialtyElementTag == Combat.Element.Fire`인 경우, P08의 `EffectiveActiveSkill` 후보로 `DA_Skill_FireIncarnate`를 선택한다.
3. 시너지 5→4, Fire 특화 아닌 Pet, E 해제 시 기본 스킬 또는 다른 상위 우선순위 스킬로 복원한다.
4. `UPetSynergyDataAsset`의 `RequiredTagCounts` 평가를 **재사용**하고 `OnSynergyChanged`에 반응한다. 단, 단순 활성 시너지 단계 5와 실제 태그 보유 수 5를 혼동하지 않는다. Fire count 정책은 `Item.Synergy.FireSet` 태그를 기준으로 명시하며 `bCountEquippedWeapon` 여부를 확정한다.
5. 기존 `GetDominantElementTag()`는 소유 아이템에서 가장 많은 속성을 계산하므로 **Pet 고정 특화 속성을 뜻하지 않는다**. 별도 `SpecialtyElementTag`가 필요하다.
6. P08의 액티브 슬롯은 원본 Pet 스킬 + 현재 적용 가능한 override 후보 중 **우선순위가 높은 하나**를 결정한다. 시너지/무기 효과가 같은 스킬을 동시에 교체하려 할 때 이중 덮어쓰기를 방지한다. 기존 시전은 스냅샷대로, 쿨다운 `ReadyAt`은 교체 후에도 유지한다.

`FireDamageBonus +0.30`을 기존 화염 보너스에 가산해 **보너스 30%p를 추가**하는 것이 v5 권장 기본안이다. 기존 보너스가 20%라면 총 보너스가 50%가 된다. 만약 디자인 의도가 *최종 화염 피해 자체를 1.3배*로 만드는 것이라면 별도의 `FinalFireDamageMultiplier` 계산 단계를 정의해야 하며 결과가 다르다.

**v5 연동** — E의 화염 보너스는 공격 생성 시 스탯 스냅샷에 반영한다. 가산 30%p는 v5 권장 기본안이다. 현행 Fire 보너스 수식은 M00에서 대조한다. H의 배율은 공격자 속성 보너스와 치명타 뒤, 대상 방어·저항 전에 적용한다. E의 패시브 등록·회수와 스킬 재평가를 분리하고, 스킬 후보가 바뀌어도 이미 생성된 시전 스냅샷과 슬롯의 ReadyAt은 보존한다.

#### E무기 장착·시너지·스킬 변경 흐름

```mermaid
flowchart TD
    A["DT_Weapon_E → DA_Weapon_E"] --> B["PetItemComponent 장착 확정"]
    A --> C["EventEffects: StatBonus + SkillOverride"]
    C --> B
    B --> D["OnEquip: FireDamageBonus +0.30 등록"]
    D --> E["PetStatComponent / SourceId 저장"]
    B --> F["현재 시너지·Pet 특화 재평가"]
    F --> G{"Fire 시너지 ≥5?"}
    G -- "아니요" --> L["기본 또는 다른 우선순위 스킬 유지"]
    G -- "예" --> H{"Pet 고정 특화 = Fire?"}
    H -- "아니요" --> L
    H -- "예" --> I["SkillOverride 후보: 불의 화신"]
    I --> J["P08 Skill Resolver 우선순위 확정"]
    J --> K["EffectiveActiveSkill 변경 / 쿨타임 유지"]
    L --> N["OnSynergyChanged 때 재평가"]
    K --> N
    N --> F
    B --> O["OnUnequip"]
    O --> P["SourceId 보너스 제거 · override 회수"]
    P --> Q["기본 스탯·유효 스킬 복원"]
```

> E의 `EventEffects` 항목도 `FWeaponEffectBinding`과 `UWeaponEffectDataAsset`을 재사용하지만, 장착/시너지 이벤트는 **적중이 아니다**. 따라서 `FCombatAttackSpec.OnHitEffects`를 검사하거나 파생 공격을 생성하지 않는다. H의 `BeforeDamage`도 `EventEffects`로 처리한다.

### P09 — 개별·전체 전술

**목적·상태** — 전술을 소유·라우팅하고 실제 행동과 분리한다. 기능, P04/P08, 최초 NOT_STARTED.

**기존 → 목표** — 기존 Follow/owner 범위와 플레이어 공유 Radar를 유지하며 Guard/Focus/Recall/Cancel을 추가. 직접 명령으로 전술을 독립 검증한 뒤 P10에서 사용자 입력을 연결한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| ADD | `S/Data/PetTacticTypes.h` | `EPetTacticCommandType`, `FPetTacticCommand`, `EPetTacticMode` | 입력과 보유 모드, cm/Actor validation | 명령/행동 분리 |
| MODIFY | `S/Character/Pet/PetCompanionAIController.{h,cpp}`, `S/Component/PetManagerComponent.{h,cpp}` | `TryApplyTactic`, `IssuePetTactic`, `IssueAllPetTactics`, 상태 이벤트 | 소유·생명 검증, 단일/전체, 우선순위/취소 | 공용 명령 진입점 |
| MODIFY | `S/AI/Pet/{BTService_PetRadar,BTTask_PetAttack,BTService_PetActiveSkill}.{h,cpp}`, `S/Component/PetCombatComponent.{h,cpp}` | 모드별 후보, 실행 가드, task abort/cast cancel | 전술이 실제 공격·이동에 반영 | 명령의 우선 처리 |
| MODIFY | `S/Item/Weapon/FireWeapon.{h,cpp}`, `S/Item/Projectile/BaseProjectile.{h,cpp}` | Focus 발사 설정과 reset | 승인한 일반 Actor 오브젝트 응답만 발사 동안 적용하고 반환 때 복원 | 기존 Enemy 전용 충돌 기본값 보호 |
| MODIFY | `/Game/AI/Pet/BB_Pet`, `/Game/AI/Pet/BT_Pet` | 모드/Guard/Focus/Recall/유효 목표, Decorators | 기존 Follow subtree와 새 우선 가지 | 동작 관측과 replan |
| REUSE | `S/Component/EnemyDetectorComponent.{h,cpp}`, `/Game/Maps/PetTest`, `/Game/Maps/PetAITest_BP_CPP` | Follow 캐시와 검증 맵 | Guard만 지역 Query, Focus는 지정 Actor 확인 | 검증된 부하/기능 보존 |

**C++ 명세** — `UENUM(BlueprintType) EPetTacticCommandType`에 Follow/Guard/Focus/Recall/Cancel, 보유 `EPetTacticMode`는 Cancel을 제외. `USTRUCT(BlueprintType) FPetTacticCommand`에 타입, `FVector GuardCenter`, `float GuardRadiusCm`, `TObjectPtr<AActor> FocusTarget`을 입력으로 두고 Controller 저장은 weak 및 세대. `bool TryApplyTactic(const FPetTacticCommand& Command)`, `EPetTacticMode GetTacticMode() const`, `bool CanEngageTarget(const FCombatTargetRef& Target) const`; private `EPetTacticMode TacticMode=Follow`, `uint32 TacticRevision=0`, `FCombatTargetRef FocusTarget`, Guard 중심/반경, 진행 중 recall move ID. native `OnPetTacticChanged(APetCompanionCharacter*, EPetTacticMode)`. Manager `bool IssuePetTactic(APetCompanionCharacter*, const FPetTacticCommand&)`, `int32 IssueAllPetTactics(const FPetTacticCommand&)`(수락 수 반환; 진단에 대상별 실패 원인 포함). Manager API의 BlueprintCallable 여부는 입력 계획 승인 시 선택. 모든 요청은 소유, Authority, 동일 World, Ready, Alive와 명령 payload 유효성을 확인한다.

- **Follow** — 기존 거리 정책 유지, 소유자 반경 바깥 공격 중단. 복귀에서 공속/active skill 실행 금지.
- **Guard** — NavMesh에 투영 가능한 유한 중심·양수 반경, Pet/적/목적지와 경로 점을 영역과 비교. 영역 밖에서 명령을 받으면 경계 안으로 이동 먼저, 그동안 공격 금지. 이동 승인 전에 partial/영역 이탈 경로를 거부하고 작은 안쪽 여유와 경계 이탈 브레이크로 회피에 대응. 소유자 위치를 Guard 목적지·탐지 원점에 쓰지 않는다.
- **Focus** — P03의 활성 Enemy/세대 또는 opt-in `PetAttackable` 일반 Actor. 다른 대상/캐시보다 우선, 일반 Actor는 자체 피해 계약과 실제 충돌 가능성 확인. `AFireWeapon`은 유효 Focus 대상의 primitive가 Projectile에 Block인지 확인하고 그 object channel을 발사별 등록한다. 해당 탄의 `FCombatTargetRef`로 일반 Actor hit를 제한하고 `ABaseProjectile` 반환 때 원본 응답을 되돌린다. 월드 장애물·기존 Enemy의 응답 계약은 보존한다. 범위/위치 조건이 무효면 발사를 중단. 대상 Destroy/세대 교체 시 Follow로 복귀하는 기본안. 좌표/경로 실패 시 다른 적을 자동 공격하지 않고 대기한다. Focus 허용 추적 거리 정책은 승인.
- **Recall** — revision 먼저 상승→Combat 기본타·시전/Focus 취소→기존 이동 abort→Owner를 목적지로 우선 이동. 승인된 근접치와 동일 revision/move ID의 실제 위치를 기준으로 완료 판단. 실패는 Recall 상태에서 제한된 backoff 재시도/진단, 성공은 Follow. 이전 Guard/Focus 복원 없음. Recall 중 Cancel은 즉시 Follow, 일반 명령 우선순위는 승인. Downed에서 남은 작업 중단하고 모든 정상 명령 실패.
- **Cancel** — 대기 명령/목적지/캐스팅을 취소하고 Follow로 돌아가는 명령. AI 행동은 Idle/Move/Attack/Cast 등의 사실로 조회하되 별도 중복 상태 저장을 최소화한다.

**에디터 명세** — 기존 키 호환: `OwnerActor` 유지, `TargetEnemy` Object의 Base Class가 `AActor` 수신에 맞는지 읽고 필요 시 신규 `TargetActor`로 모든 native selector를 함께 이행하거나 기존 키 타입을 넓힌다. `TacticMode` Enum, `GuardLocation` Vector, `FocusActor` Object, `bRecallActive` Bool의 추가 제안. Planner/검증용 Command 상태는 BB에 복제하고 실제 소유는 Controller. `BT_Pet`에서 사용 가능 여부/Recall/복귀→Guard 또는 Focus→기존 Follow 전투 순. 경쟁 가지에서 Abort Both/조건 실패 Self를 조합하고 runtime debugger로 확인. MCP 그래프/키 조회 및 수동 BT Editor 저장. 일반 대상 시험은 격리 월드의 태그, UE Damage 응답과 Projectile 차단 응답을 준비한다. WorldDynamic 대상과 적 탄환의 pool 공유도 시험한다.

**절차** — ① 명령 데이터와 Controller 소유 모델, Manager 개별/전체 API. ② 이름·키 타입 계획에 따라 BB, BT, Radar 및 공격/스킬 stop. ③ Guard Nav 검증·Focus 세대·Recall 완료 분기. ④ PIE에서 두 Pet 명령과 플레이어 이동, 경로 실패·취소 회귀.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| Follow/Guard | Editor Build + PIE, NavMesh, 장애물과 2 Pet | 범위 이탈, 개인 Guard 설정, 플레이어 장거리 이동, 우회 경로 시도 | Follow 복귀/Guard 유지와 반경 외 추격 금지. 플레이어가 떠나 Guard가 따라오거나 경로 이탈 발사하면 실패. |
| Focus | PIE, Enemy와 태그 일반 Actor, 월드 장애물 | 공격 중 일반 Actor 지정, 태그 없음/아군 거절, 반환 적 세대 변화 | 지정 Actor 우선. 무효/다른 세대에 피해 없음. 대상 유효성 상실 처리 일치. |
| Recall/Cancel/Downed | PIE, 이동/공격/cast 중, 2 Pet 중 1 Downed | 개별→전체 Recall, 경로 실패, 도착, 재명령, Cancel | 기본타/시전/이동 즉시 중지 후 전환. 도착 시 무조건 Follow. Downed 미수락·타이머 없음. |
| 저장/구획 | Behavior Tree Editor, Stop PIE 후 저장 | 키 타입/관찰/Abort/다른 테스트 BP 확인 | 기존 Follow 및 SkillService 유효. Compile/저장 실패나 asset 변경이 승인 범위를 벗어나면 실패. |

**위험·복구** — Guard Nav 경로 제한과 on-demand 지역 탐지 비용은 P11에서 계측한다. 구 BT/BB와 이 단계 native selector를 한 단위로 복구하고 P08 자동 시전 확인. **완료** — 전술별 takeover·중단·세대·소유·동일 그룹 회귀가 검증됨.

### P10 — Pet HUD·명령 표시

**목적·상태** — 현재 선택 Pet의 UI와 개별/전체 전술 명령 연결. 통합, P02/P06/P09, 최초 NOT_STARTED.

**기존 → 목표** — 현재 상세 보기의 이벤트를 선택 필터와 수명으로 제한한다. HP·Downed·시너지·스킬·전술을 선택 상태에서 표시하고 실제 권한과 목표 검증은 Controller/Manager로 보낸다. Lobby/Pet 선택·상점/레벨업 위젯 동작 보존.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/UI/{PlayerHUDWidget,PetSelectionWidget,PetDetailWidget,PetStatusWidget}.{h,cpp}` | `InitializeWidget`, 선택/제거/갱신, `NativeDestruct`, 신규 바인딩 | weak selected/재구성·subscribe/unsubscribe, HP/Downed/active skill/시너지/전술 표시 | 대상 변경의 일관성 |
| MODIFY | `S/Core/DefaultPlayerController.{h,cpp}` | `TabToggle`, 전술 명령 입력 경로 및 UI 전환 | 명령 승인·월드 조준·선택/전체 dispatch·입력 복귀 | 기존 pause/store와 안전한 조작 |
| MODIFY | `/Game/UI/PetDetail/WBP_PetDetailWidget`, `/Game/UI/PetSelectedWidget/WBP_PetStatusWidget` | UI 컨트롤·표시와 부모 계약 | 상태 및 명령 전달용 선택적 widget 연결 | 종·별도 앱 입력 분리 |
| REUSE | PlayerHUD/Selection, PetStat/Item/Tooltip WBP, Lobby 계열, ItemStore, LevelUpReward WBP | 기존 이름/동작 | 구조 readback·회귀. 신규 항목 스타일은 승인 후 확정 | 사용자 UI 보호 |

**C++ 명세** — HUD private `TWeakObjectPtr<UPetManagerComponent> BoundPetManager`, `TWeakObjectPtr<APetCompanionCharacter> SelectedPet`, 저장한 delegate handle들. `void UnbindPetEvents()`, `void HandlePetItemReceived(APetCompanionCharacter*)`, `HandlePetSelected` 종료/재선택 처리. Detail은 선택 Pet의 HP/Life/Skill/Synergy/Tactic 변경 핸들과 일회 snapshot을 사용하고 `void ClearPetDetail()`, `void UnbindSelectedPet()` 및 필요한 상태 handler 추가. Selection은 Actor별 status row 상태 수명과 기존 동작을 유지. Downed 표시는 선택 불가 설정과 구별한다. `UFUNCTION`을 가진 입력/클릭 핸들러를 해당 WBP/Delegate에 맞추고 새 위젯 필드는 필요할 때만 `BindWidgetOptional`. C++ 진입점 제안 `bool SubmitPetTacticRequest(APetCompanionCharacter* SelectedPet, const FPetTacticCommand&, bool bForAll)`. Guard/Focus 지정은 Controller의 승인된 월드 조준 trace 및 취소 루틴이 payload를 만든다. 상점·보상 focus가 열려 있거나 선택 요청 충돌 시 명령을 중단/거부. 프레임 polling은 사용하지 않고 실제 need가 확인된 쿨타임 표시는 표시될 때만 제한 주기로 읽는다.

**에디터 명세** — `UPetDetailWidget`의 `PetItemWidget`/ `PetStatWidget`, `UPetStatusWidget`의 기존 3개 Binder 유지. 제안 추가 표시 `PetHealthBar`, `PetLifeStateText`, `PetTacticText`, `PetSkillText`와 선택/전체 명령 UI. 실제 Widget ID·슬롯·버튼·거리 지정 UI와 로컬 pause 전환 정책은 단계 승인에서 확정. 기존 Tab 상세 창은 게임을 일시정지하므로 월드 위치/대상 지정 흐름은 꺼낸 시점의 focus·입력 상태를 명시적으로 저장·복원. 상세 기존 pause를 필요 없이 변경하지 않는다. `widget(read_tree)`/BindWidget 조회 후 필요한 편집·compile/save schemas 확인, 불가 시 Designer 수동으로 설정. P10의 기본 변경 목록은 별도 Input Action/Mapping asset을 포함하지 않는다.

**절차** — ① 구독 생명과 선택 필터부터 안정화한다. ② 두 WBP에서 승인된 BindWidget과 명령 요소를 연결한다. ③ Controller에서 개별/전체, Guard/Focus 조준, Cancel 또는 종료 시 input restore. ④ UMG compile, readback, PIE 회귀.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 표시·수명 | Editor Build + WBP Compile + PIE, Pet 2개 | 상세 보기 재열기·재초기화, 선택 외 Pet 아이템/HP 변경, 선택 Pet 제거 | 선택한 Pet만 표시, 변경 1회, 선택 제거/재선택 시 이전 구독 0. Binder 누락·빈 선택 접근은 실패. |
| 명령·입력 | PIE, 동일 맵, 선택/전체 제어, 상점·레벨업 overlay | Focus/Guard 성공·취소, Recall/Cancel, UI 닫기·Downed | 권한·목표 계약 유지, 커서/focus/pause/이동 입력 복원. 다른 UI 열림에서 명령 섞임은 실패. |
| 기존 UI 회귀 | PIE, Lobby→PetTest, 골드·레벨 조건 | Lobby 버튼·숨김/보상·구매·tooltip·GameOver 실행 | 기존 UI 접근 및 아이템/골드 결과 유지. 새 표시가 입력·가시성을 방해하면 실패. |

**위험·복구** — C++ Binder와 WBP 저장 결과를 함께 복구. 재초기화와 화면 제거/재생성 순서 차이 검증. **완료** — 두 WBP readback/compile, HUD 구독·실제 명령·기존 UI 회귀 통과.

### P11 — Pet별 애니메이션·전체 회귀

**목적·상태** — 두 Pet Skeleton에 외형·행동 상태가 나타나고 전체 조합이 회귀를 통과한다. 통합, P07/P10, 최초 NOT_STARTED.

**기존 → 목표** — CDO Mannequin과 DA 별도 Skeleton의 조합을 Pet별 DA의 애니메이션 구성으로 교체한다. Idle/Walk/Run/Basic/Skill/Hit/Downed를 확인하고 기존 C++ 피해·전술 타이밍을 유지한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Data/PetBaseDataAsset.h`, `S/Character/Pet/PetCompanionCharacter.{h,cpp}` | AnimClass/몽타주 refs·Anim 초기화·Gameplay 이벤트 | Mesh 먼저, Skeleton 호환·표시 fallback, 생명/이동 snapshot | 다른 Skeleton 안전 지원 |
| MODIFY | `S/Component/PetCombatComponent.{h,cpp}` | 기본 공격/스킬 cast presentation 이벤트 | 시작·취소·적중·종료의 시각 재생 신호 연결 | gameplay와 애니메이션 동기 |
| MODIFY | `/Game/Data/Pets/DA_Pet_Test_01`, `DA_Pet_Test_02` | AnimBP 및 상태 몽타주 연결 | Skeleton 각각의 설정 readback | Pet별 Mesh 기준 |
| ADD | 각 Skeleton용 AnimBP 및 승인된 Montage 후보 | 정확 패키지·부모·slot 이름은 승인 시 확정 | 이동 상태/스킬/Hit/Downed 표현 | 승인 전에 실제 패키지 후보와 경로를 명시 |
| REUSE | 두 Polyart Skeleton·Mesh·아래 호환 클립·기존 BP 두 개 | 원본 및 CDO, weapon root fallback | 소켓/애셋 유지, 테스트 조합 | 사용자 원본 보호 |

**C++ 명세** — Pet DA의 `TSoftClassPtr<UAnimInstance> PetAnimClass`와 선택 `TSoftObjectPtr<UAnimMontage>`를 BasicAttack/SkillCast/HitReact/Downed 용도로 제안. `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)`. P01 초기화에서 Mesh Readback 후 매치된 AnimClass; 참조 누락 또는 Skeleton 불일치 시 로그와 승인된 장착 fallback, 유효 BP 애셋 로드 실패가 발생해도 gameplay 상태를 변경하지 않는다. Actor public read-only snapshot(BP 표시에 필요할 때 승인), `void ApplyPetAnimationSetup()`과 상태 이벤트 구독/EndPlay 해제. Combat native 기본 공격 commit, cast start/cancel 이벤트 및 수명 ID. Damage나 revive를 몽타주 Notify에서 실행하지 않는다. 재생 우선순위는 Downed→Skill Cast→Hit React/Basic→Locomotion이며 동일 상태에서 중복 재생 방지. 이동·Slot/Root Motion 정책이 기존 AI 이동을 덮지 않게 in-place를 기본으로 한다. 무기 소켓이 미확인/없으면 기존 actor root 부착 및 위치를 사용하고 명시적 소켓 추가는 별도 승인.

**실제 애니메이션 입력** — 기준 디렉터리 `/Game/FabAsset/MonsterForSurvivalGame/Animation/Polyart/`. 에디터 조회로 각 클립의 Skeleton 참조 확인. 기존 클립의 용도 변경과 리타깃은 승인 항목으로 구분한다.

| Pet | 하위 폴더 | 확인한 클립 패키지명 | 제안 사용 |
|---|---|---|---|
| Pet_01 | `Mushroom/AngryVersion` | `Mushroom_IdleNormalAngry_ANIM`, `Mushroom_walkFWDAngry_ANIM`, `Mushroom_runFWDAngry_ANIM` | Idle/Walk/Run |
| Pet_01 | `Mushroom/AngryVersion` | `Mushroom_Attack01Angry_ANIM`, `Mushroom_GetHitAngry_ANIM`, `Mushroom_DieAngry_ANIM` | 기본타/리액트/Downed 후보 |
| Pet_02 | `TurtleShell` | `TurtleShell_IdleNormal_ANIM`, `TurtleShell_Walk_ANIM`, `TurtleShell_Run_ANIM` | Idle/Walk/Run |
| Pet_02 | `TurtleShell` | `TurtleShell_Attack01_ANIM`, `TurtleShell_GetHit_ANIM`, `TurtleShell_Die_ANIM` | 기본타/리액트/Downed 후보 |

**에디터 명세** — AnimBP parent는 `UAnimInstance` 기반으로 시작, 필요한 snapshot getter만 읽는다. Skeleton별 state machine/Slot Montage를 개별 검증. Mesh tool의 sockets 0과 Skeleton Socket 탭 결과를 비교. Cast 전용 소스가 미확정이므로 호환 attack/gesture를 임시 승인하거나 새 asset 경로·콘텐츠 승인. `animation` category 비활성 환경에서는 AnimBP/Skeleton/Montage Editor에서 수동으로 연결·compile·저장. 진행 중 작업본인 BP2는 기존 값으로 유지하고 필요한 변경 시 별도 승인 및 보존 확인.

**절차** — ① Positional/Animation/Skeleton readback과 후보 매칭을 확인한다. ② DA·runtime apply와 Gameplay→Presentation 이벤트 연결. ③ 두 Skeleton 애셋을 설정 후 순차 Compile/Save. ④ P07과 P10 이후의 상호작용까지 전체 회귀하고 P00 수치와 비교. ⑤ 승인된 Win64 Development 패키지 또는 cook smoke로 soft refs 로드를 확인한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| Skeleton·시각 | Editor Build + AnimBP Compile + PIE, 두 종 장착 | Idle/Walk/Run→basic/cast/hit/Downed, 취소·재스폰·소켓 없음 | 애니메이션 레퍼런스 매치·실재생, 리피트 Downed 없음, 잘못된 Skeleton/T-pose/동작 타이밍 변경은 실패. |
| 통합 회귀 | MainLobby→PetTest PIE 및 승인된 Win64 cook | 상점·보상 교체→시너지 승강→전술·스킬/proc/DoT→Downed·맵 변경 | 이전 단계의 필수 회귀 동작, soft refs 패키지에서 로드, 잘못된 피격/보상 없음. |
| 성능 | 승인된 동일 PC/동일 맵·wave·고정 설정, 예: 1/4/8 Pet | P00 전후 동일 전투 구간 3회, Unreal Insights와 pool stats | GameThread/BT/team query/timer/pool 수·최대와 분포 기록. 지속적 actor/timer 증가, 미승인 성능 허용치 초과나 재현 불가면 보류. |

**위험·복구** — Anim mode 교체와 레거시 비주얼을 비교하고 프레임 드롭의 game thread/anim 원인을 구분. 변경한 AnimBP/Montage/DA만 되돌린 뒤 P10과 전투 smoke. **완료** — 2 Skeleton 표시·기존 gameplay·cook 포함 승인된 필수 검증 통과, 성능 비교 기록.

## 8. 테스트 및 회귀 검증 계획

- **자동화** — P02 Stat/소스/실패 원자성, P03 저항/활성 세대, P05 스택/만료, P06 tier diff, P07/P08 v5 QA(WFX-001~023)의 참조 검증·프리로드·Lease, 고정 시드·RNG 호출 수, 피해/보상·풀 세대, 장판 타이밍·독립 중첩·화상 갱신·안전 예산, P08 E 보너스/스킬 복원·슬롯 쿨다운, P09 명령 우선순위를 고정 입력으로 검증한다. `S/Tests/` 아래 신규 테스트는 해당 단계 Change Plan에 파일별 승인. P01 수명 자동화와 P02 계약 자동화를 추가·실행하며 단계별 결과는 해당 절에 기록한다.
- **PIE/기능 회귀** — P00 기준선과 동일한 MainLobby→PetTest에서 두 종 및 동일 종 두 Actor, Guard가 필요한 장애물/NavMesh, 유효/무효 일반 Actor, Enemy pooled wave를 사용. 개별 UI 검증과 실제 전투 상호작용을 구분. 각 레벨업/상점 지급의 선택·Gold·Stat과 동일 적의 보상 이벤트 수를 기록한다.
- **진입점 보호** — C++ 컴파일·UHT 결과, 각 수정 WBP/AnimBP의 Editor compile과 저장/재열기, BT/BB의 키 타입/관찰/Abort, 실제 UI 입력/포커스/PIE를 각각 기록한다. 테스트하지 않은 범위를 장부에서 표시하고 실패나 미검증으로 남은 필수 조건은 COMPLETED 불가.
- **성능** — P07의 WFX-023에서 장판 1/10/48개와 대상 10/30/64명 부하를 비교한다. P11에서는 P00의 설정과 구간을 동일하게 맞추고 BT 서비스/Navigation 요청, 활성 발사체/풀/타이머/상태, 게임 스레드 및 반복 종료 후 잔류를 수집한다. 프레임 기준·하드웨어·표본 수와 승인 허용치를 같이 기록하며 측정 전에는 개선 수치를 주장하지 않는다. P05에서 이관된 실제 맵 PIE에서는 다수 대상에 상태이상을 동시·분산 적용하고 프레임당 타이머 콜백·피해 호출 횟수와 게임 스레드 시간을 비교한다.

## 9. Codex + UE-MCP 작업 규칙

1. 예를 들어 “PetSystemRework.md의 P03 단계 시작”을 받으면 현 브랜치/HEAD, `git status --short`, 적용 AGENTS, 문서의 정확 Phase ID·상태, 단계의 변경 범위 및 직접/전이 선행 완료 기록을 확인한다. 의존 단계가 미완료이거나 실제 코드/애셋이 달라졌으면 차이·영향·필요 승인부터 보고한다. 다음 단계는 사용자가 지정한다.
2. 소스 호출·BP 참조·애셋의 released/dirty/PIE 상태, 기존 사용자 작업 체크포인트를 읽기 전용으로 확보. UE-MCP gateway `guide` 후 `project(get_status)` 및 project/map 일치 확인, 대상 category의 search→describe→읽기. 프로젝트가 안내한 별도 prompt/resource가 노출되면 해당 가이드를 적용한다. 접근 불가 시 수동 대안과 확인 격차를 남긴다.
3. 실행 전 AGENTS의 **파일별 3열 Change Plan**을 보여준다. `.h/.cpp` 한 주제, 각 에셋/맵 별도 주제. 시그니처/멤버 접근·초기값/모든 바인딩·콜백·종료/빌드·설정·문서 상태 갱신과 테스트를 범위에 넣는다. 과제 문서의 5열 표는 단계 범위 인덱스다. 명시 승인 후 IN_PROGRESS/필요한 파일 수정. 승인된 파일·심볼·행동·접근을 바꿔야 하면 완료 범위와 새 계획을 제시하고 재승인.
4. 기존 native class/Blueprint 계약 및 Runtime module 경계를 보존. C++에서 BOM/CRLF/tabs, UE 5.8.4 API, UHT/GC, 정확한 `@file`와 한국어 `@brief`, `[ExactClassName]` 로그를 적용. 변경되는 .uasset/.umap은 에디터 도구/수동 UI에서만 수정. Stop PIE 후 WBP/BT 구조 편집·compile. 전체 UBT 빌드 전에 승인 및 Editor 종료. Editor 재시작/플러그인 추가/설정 변경/테스트는 그 단계 승인 범위에서 진행.
5. Unreal 조회는 `/Game/...` 정확한 경로로 하고, Toolset Registry에서 실제 UE 5.8 가용성을 확인한다. 현 연결에서 epic/animation/PIE category의 비활성 상태를 바꾸지 않는다. WBP는 트리/부모/required/optional/animation binding, slot/property를 구별한다. 쓰기 작업은 readback, compile, save 및 재열기 검증. timeout/disconnect 뒤 readback 후 필요한 경우에만 재시도. rollback record가 있어도 기존 사용자 변경까지 되돌아가는지 확인한다.
6. `git diff`/`git diff --check`, 테스트 로그 및 실패·복구 기준을 확인하고 문서의 해당 Phase 상태와 진행 기록만 갱신. 목표가 검증됐으면 COMPLETED, 재작업이면 IN_PROGRESS, 외부 조건이 필요하면 BLOCKED와 해제 조건. 사용자 변경을 보존하고 커밋/푸시/브랜치 전환은 별도 승인. 한국어 보고에서 변경 경로·실행한 검사·미검증 Editor 확인을 표시한다.

## 10. 미확정 사항

| 시점 | 미확정 사항 | 결정/확인 방법 |
|---|---|---|
| P00 | 첫 Radar tick의 순서, Prod/배치 Pet의 Owner 공급, active NavMesh, 실제 Projectile/Pet/Enemy 충돌 응답 | PIE debugger·BP CDO/Components·BT Runtime Debugger. 실제 셋업을 기준선에 기록. |
| P02 | Override 우선키 및 과거 단위 값, 교체 무기 인벤토리 반환 여부, 실패 UX, 보상 풀 확대 | 기존 Item GUID 소비자를 재조회. 기본안은 교체 무기 소유 종료, 실패 원상 유지, 보상 풀 그대로. 사용자 승인. |
| P03/P04 | 기존 Lightning/Wind 상품의 Normal 기본 적응, 속성 보너스의 10~50 단위, 환경 kill 보상, 방어 곡선 및 다운 후 in-flight 공격 | 데이터 표본과 피해 fixture 비교. 기본안은 이미 발사된 피해 유지, Downed/제거 후 신규 기본 공격 금지. 이미 생성된 공격 스펙의 후속 효과와 장판 수명은 P07 계약을 적용. 초기 Poison/Bleed 상품 추가 및 적 타깃 우선권 승인. |
| P04 | 부활 규칙 | 명시적 추후 설계. 이번 단계는 Downed 유지 계약·테스트. |
| P05/P06 | Burning/Wet/Frostbite/Poisoned/Bleeding 실수치·기간·중첩·원천 공유, 시험용 +999와 실전 tier 충돌 | fixture 검증 후 콘텐츠 값 승인. Wet 연쇄 반응 등 구체 기능은 새 설계 승인. |
| P07/P08 | A/B 반경 또는 지름, A 폭발 화상 확률, 효과별 피해·대상 수, C 면역, F 획득·Downed, G 스택·낙뢰, E Fire 보너스 연산·장착 무기 태그 집계·스킬 우선순위, Player 회복·버프, 화상 재적용 피해 귀속, 리소스 및 성능 한도 | B의 생성 30%·화상 20%와 1~30초 공격·독립 중첩·화상 갱신은 설계 계약으로 둔다. A 화상 20%는 설명용 예시다. 장판 3/48과 안전 예산 4/32/128/64는 권장 초기값이며 M00 기준선·부하 테스트로 조정한다. 구현 위치·공식·애셋 실값은 M00에서 확인한다. |
| P09/P10 | 추적 거리, Guard 경계/부분 경로, Recall 허용 오차 및 pending 중 명령 정책, Focus 대상 유실 기본 상태, UI 명령 입력/표시 | 제안 계약으로 단계 계획 제출. Guard/Focus/Recall의 확정 의미 유지. |
| P11 | Skeleton socket(지원 범위), 승인 Cast 클립과 AnimBP/Montage 패키지명, 패키징 참조·성능 허용치 | Skeleton/AnimBP Editor, cook smoke, 기준선 비교. 이름 후보가 승인되기 전 기존 자산으로 인용 금지. |
| 전 단계 | 라이브 Bridge의 writer schemas, Blueprint 실제 컴파일/PIE, Native Toolset 재확인 | 관련 단계에서 조회와 실행 구분. `blueprint(read_node_property)`는 BT 입력에 “Blueprint not found”였고 BT의 일부 노드 속성은 소유 객체 조회로 확인. 남은 상세는 BT Editor에서 확인. |

## 11. 진행 기록

| 날짜 | 범위 | 변경 파일 | 검증·상태 |
|---|---|---|---|
| 2026-11-28 KST | 계획 작성 전 읽기 전용 분석, P00 기준선 입력 | `Docs/Plans/PetSystemRework.md`만 추가 | 소스/호출부·설치 엔진·설정·Git 검토. UE-MCP 라이브 애셋 readback 성공 및 조회 한계는 2절. Build, Blueprint Compile, Automation, PIE, 시각 검증은 이번에 실행하지 않았다. P00~P11은 NOT_STARTED. |
| 2026-11-28 KST | P00 진단 로그 개정 및 부분 기준선, `feat/pet-system` `c50e92c` | PetCompanionAIController.cpp, PetCompanionCharacter.cpp, PetManagerComponent.cpp, PetCombatComponent.cpp, PetItemComponent.cpp, PetSystemRework.md | 사용자 제출 로그와 기존 Pet_01 PIE 로그에서 Possess 메시지 → DA 완료 → Owner 설정 순서 확인. 사용자는 디버그 아이템 지급과 반복 무기 지급 시 ImGui 레코드 증가를 재현. 로그 형식·변경 범위·git diff --check 확인. UE-MCP에서 프로젝트 Editor가 열려 있어 전체 빌드는 보류했고 신규 코드의 PIE는 실행하지 않았다. 첫 Radar, 새 로그의 두 종 실행, 시너지·상점·보상·HUD·수명 회귀는 확인 대기. IN_PROGRESS. |
| 2026-11-28 KST | P00 사용자 PIE 결과 수신 | PetSystemRework.md | Pet_02의 첫 BT 시작 API 성공이 DA 적용·Owner 설정보다 빠름을 확인. Stat 7개 및 무기 레코드 6개, 총 13개와 무기 Actor 교체 요청을 확인. 시너지 DA 1개 로드 후에도 집계 대상 0. 신규 로그의 런타임 출력은 사용자 실행으로 확인했고 빌드 명령·결과는 제출되지 않았다. 남은 기준선과 미확인 항목은 P00 상세에 기록. IN_PROGRESS. |
| 2026-11-28 KST | P00 AI·상점 사용자 추가 결과 | PetSystemRework.md | Radar→Wait→거리 이탈→Follow Owner→Wait와 상점 지급 정상 보고를 기록. 아이템/Pet 제거는 UI 경로 미발견으로 미실행. 현재 소스의 종합 디버그 패널 제거 버튼·호출 경로와 Alt+Q 설정을 확인해 P00에 안내 추가. HUD 수명과 제거 후 상태는 확인 대기, IN_PROGRESS. |
| 2026-11-28 KST | P00 사용자 테스트 완료 보고·Pet 제거 및 시너지 결함 | PetSystemRework.md | 사용자 테스트 완료 보고를 기록. Pet 목록 1개 제거·잔여 0·Destroy 반환 1과 HUD 제거 정상 확인. Stat_Fire_01을 포함한 지급 후 전체 16개에서도 DA보유아이템/태그 0으로 시너지 집계 결함 재현. 아이템 제거·스탯 복원·무기/풀 잔류 등 필수 세부 증거는 미확인으로 유지하여 P00은 IN_PROGRESS. C++·애셋 편집/빌드/PIE 실행 없음. |
| 2026-11-28 KST | P00 Stat 원복·발사체 풀 잔류 사용자 결과 | PetSystemRework.md | Stat 지급 시 증가·제거 시 감소하여 원복 확인. Pet 제거 후 풀 잔류, 무기 교체 시 Arrow 풀 제거/Bullet 풀 잔류 관측 기록. 무기 종료 경로와 클래스별 참조 수 코드 확인, Bullet 차이의 실제 원인은 미확정. P01/P02/P03 회귀 입력에 연결. 문서만 갱신, 빌드/PIE 미실행. |
| 2026-11-28 KST | P00 최종 완료 | PetSystemRework.md | 사용자 확인으로 Pet 선택·진입·거리 이탈·복귀, 다중 Pet HUD, 전투·레벨업 보상 정상 기록. 앞선 상점·Stat 원복·HUD 제거와 결함 기준선을 합산. PIE 종료·재시작은 사용자 명시 지시로 미실행·완료 범위 제외. 초기화 상세·무기/풀·시너지 수정 검증은 해당 후속 Phase에 연결. P00 COMPLETED, P01 이후는 NOT_STARTED. 이번 갱신은 문서만 수정, 빌드/PIE 실행 없음. |
| 2026-11-28 KST | P01 구현 착수 | Pet 초기화·AI·Manager·Item·Combat·BaseWeapon·FireWeapon·ObjectPoolSubsystem 헤더/CPP, PetLifecycleTests.cpp, PetSystemRework.md | 승인된 개정 범위 구현. 미저장 패키지 0 확인 후 Editor 정상 종료. UHT 통과, UBT·자동 검증 진행 중. 테스트 가이드 작성, P01 IN_PROGRESS. |
| 2026-11-28 KST | P01 코드·자동 검증 및 테스트 가이드 | PetCompanionCharacter/AIController, PetManager/Item/CombatComponent, BaseWeapon/FireWeapon, ObjectPoolSubsystem의 헤더·CPP, PetLifecycleTests.cpp, PetSystemRework.md | UHT·UBT·링크 성공. 수명 Automation Success(errors=0, 의도된 실패 입력 경고 14개). 첫 컴파일 및 첫 테스트 실패는 원인 수정 후 재검증. 두 종·재호출·실패 회수·외부 파괴·공유 풀·Owner 종료 확인. Editor 재실행 ready. 실제 로비/UMG/전투/PIE 재진입은 수동 확인 대기. IN_PROGRESS. |

| 2026-11-28 KST | P01 최종 완료·사용자 수동 테스트 | PetSystemRework.md | 다중 Pet 무기 변경 지급 후 디버그 창의 풀 제거, 로비 선택 후 Pet 외형, 거리 이탈 Follow·도착 Wait 정상 확인. 공격 중 PIE 종료·재진입 이상 없음 보고. 기존 UHT/UBT·링크 및 수명 Automation Success와 합산하여 P01 COMPLETED. 이번 갱신은 문서만 수정, 추가 빌드/PIE 실행 없음. P02 이후 NOT_STARTED. |

이후 행에는 Phase ID, 승인 범위, 실제 변경 파일/애셋, 실행한 명령 또는 에디터 절차, 결과/미실행, 차단 사유와 해제 조건을 기록한다.
| 2026-11-28 KST | P02 구현·자동 검증·수동 가이드 | PetItemComponent·PetCombatComponent·PetStatComponent·PetManagerComponent·ItemPoolSubsystem·PlayerExperienceComponent·DefaultPlayerController·LevelUpRewardWidget·디버그 지급/제거·PetCompanionCharacter·PetStatTypes·PetItemStatTests·Pet DA 2개·PetSystemRework.md | 무기 0/1 슬롯, 실패 보존·환불, Source 배치·snapshot·공속0 및 확률 단위 구현. UE5.8.4 Editor 빌드·링크 성공, 최종 P01/P02 Automation 3/3 Success(errors=0), 첫 실패 fixture 수정 이력과 기존 startup 오류 기록. 두 DA CriticalRate=0.50 저장·재시작 조회 확인. 수동 테스트 세 묶음 결과 대기, P02 IN_PROGRESS·P03 이후 NOT_STARTED. |
| 2026-11-28 KST | P02 완료·사용자 수동 테스트 | PetSystemRework.md | 무기 제거 후 공격 중단, 중복 지급 시 무기 1개 유지, 상점 구매 후 품절 정상 보고. 추가 답변으로 레벨업 보상 1회 지급·화면 종료와 Stat 지급·제거 시 원복 정상 확인. 기존 Editor 빌드·자동 검증과 합산하여 P02 COMPLETED. 별도 보고 없는 골드 부족·연타별 차감·다중 Pet 선택·HUD 대조는 수동 통과로 확대하지 않음. 문서만 수정, 추가 빌드·PIE 미실행. P03 이후 NOT_STARTED. |
| 2026-11-28 KST | P03 구체 계획 승인·구현 착수 | CombatDamageEvent 신규·공통 피해·적 준비·발사체/풀 수명·속성 설정·검증 | 사용자 확정: 비Pet 처치 보상 없음, 기본 속성 보너스 비율 통일. 준비 전 충돌 방지, 세대 및 공격 ID 검사, 원본 Pet 제거 후 발사 snapshot 유지, 진행 중 탄 반환 후 풀 제거 구현. UHT/첫 Editor 빌드 통과, 신규 자동 검증 빌드·데이터 반영 진행 중. P03 IN_PROGRESS. |
| 2026-11-28 KST | P03 구현·데이터·자동 검증·수동 가이드 | CombatDamageEvent 신규, CombatTypes·PetWeaponItemDataAsset·BaseWeapon·StatTypes·PetCombat·FireWeapon·Base/BulletProjectile·ElementCombat·BaseEnemyCharacter·EnemySpawner·BaseEnemyAIController·PetRadar/AttackTask·ObjectPoolSubsystem·태그 설정·무기 DA3/Pet DA2·PetDamageTests·PetItemStatTests·PetSystemRework.md | UHT·UE5.8.4 Editor 빌드/링크 및 P01/P02/P03 Automation 최종 6/6 Success(errors=0, warnings=26). Bullet/Arrow 명중·피해·보상·세대·공유/진행 중 탄·재등록·반환 검증. 승인 DA 저장·재조회, 보호 파일 6개 해시 일치. 실제 PIE/물리/시각·스폰·보상 흐름은 수동 세 묶음 확인 대기. 기존 startup 오류 유지. P03 IN_PROGRESS. |
| 2026-11-28 KST | P03 완료·사용자 로그 및 수동 결과 | PetSystemRework.md | 첨부1,544줄 분석: 피해115·명중115·준비81·사망81, 공격 ID/세대별 중복 사망·HP 수치 불일치 없음. Fire/Ice 명중·저항과 Bullet 활성3→2→1→0 후 정리 확인. 사용자 교체·Pet 제거·기존 플레이 보상 이상 없음 보고. Water 수동 로그·육안 FX는 별도 확인 근거 없음으로 유지. 기존 자동 검증6/6과 합산해 P03 COMPLETED, P04 이후 NOT_STARTED. 문서만 변경·추가 실행 없음. |
| 2026-11-30 KST | P04 구현·자동 검증 | PetStatTypes.h, PetBaseDataAsset.h, PetStatComponent, PetCompanionCharacter, PetCompanionAIController, PetCombatComponent.cpp, BaseEnemyCharacter, PetHealthTests.cpp, PetSystemRework.md | HP·Downed·최근접 대상 전환, Downed 전 탄 유지 구현. Editor 빌드·링크 및 Pet 자동화 8/8 통과. 실제 맵 PIE 수동 검증 대기. |
| 2026-11-30 KST | P04 완료·사용자 수동 결과 | PetSystemRework.md | Player 추적은 의도와 일치. HP 감소·Downed 후 공격 중단 사용자 확인. 이전 탄 명중은 자동 확인·수동 미확인. 빌드·자동화 8/8 및 사용자 결과를 합산해 P04 COMPLETED. |
| 2026-11-30 KST | P05 공용 상태이상 구현·자동화·PIE 진입 확인 | CombatStatusEffectTypes.h, CombatStatusEffectDataAsset.h, CombatStatusEffectComponent.h/.cpp, CombatDamageEvent.h, PetWeaponItemDataAsset.h, BaseWeapon.h/.cpp, PetCombatComponent.cpp, BaseEnemyCharacter.h/.cpp, PetCompanionCharacter.h/.cpp, DefaultGameplayTags.ini, PetStatusEffectTests.cpp, PetSystemRework.md | UE 5.8.4 UHT·UBT·링크, git diff --check, Pet 자동화 9/9 통과. 초기 자동화는 추상 무기 클래스와 Pet 오너 누락 픽스처를 수정하고 재실행. 격리 월드 적 8마리에서 동시/분산 예약의 프레임 최대 DoT 피해 8/1회를 확인. /Game/Maps/PetTest PIE 진입 및 종료 확인, dirty package 0. 기존 DT 구조체 초기화 로그 유지. 실전 DA·DT는 수정하지 않았으며, 상태 적용이 설정된 실제 맵의 다수 대상 PIE 및 게임 스레드 시간 측정은 미실행. P05 IN_PROGRESS. |
| 2026-11-30 KST | P05 완료·화상 실전 검증 | PetSystemRework.md | 상태이상 DA 6개 및 무기 DA 3개 연결 재조회. 첨부 로그 106줄에서 명중·직접 피해 ID 일치 21건, 화상 생성 3건·갱신 1건·주기 피해 13건·만료 3건 확인. 기존 UE 5.8.4 빌드·Pet 자동화 9/9와 합산해 P05 COMPLETED. Wet·Frostbite 실제 발동과 정확한 타이머 간격·해제는 첨부 로그에서 미확인. 실제 맵 다수 대상 성능 검증은 승인에 따라 P11로 이관. 이번 마무리는 문서만 변경했으며 추가 빌드·PIE 미실행. |
| 2026-11-30 KST | P06 승인·구현 착수 | PetItemComponent, PetStatComponent, PetCombatComponent 헤더·CPP, PetSynergyDataAsset.h, PetSynergyTests.cpp, PetSystemRework.md | 기존 Fire DA·무기·Stat 태그를 읽고 조건 태그 차이 확인. C++ 및 자동화 구현, Editor 빌드 진행 중. Fire DA 조건 변경 승인 대기. P06 IN_PROGRESS. |
| 2026-11-30 KST | P06 코드·자동화 검증 및 PetTest 기준선 | PetItemComponent.h/.cpp, PetStatComponent.h/.cpp, PetCombatComponent.h/.cpp, PetSynergyDataAsset.h, PetSynergyTests.cpp, PetSystemRework.md | UE 5.8.4 UHT·UBT·링크와 최종 BornToEndure.Pet 자동화 10/10 통과, 테스트 오류 0. 4→5→10→9→4, Defense 100↔1099, 준비 무기 회수·재시도, Source 격리·정리 로그 확인. PetTest PIE에서 두 Pet의 DA 비동기 로드와 기존 조건 불충족, 종료 정리 확인. Fire 에셋 재조회에서 조건 Combat.Element.Fire ×1, Defense +999, bCountEquippedWeapon=false. 조건 변경 승인 및 저장·재조회, 실제 맵 활성·원복·ImGui 확인 대기. P06 IN_PROGRESS. |
| 2026-11-30 KST | P06 테스트용 시너지 데이터 적용·검증 | DA_Synergy_P06_Fire_02·Fire_04·Ice_02·Ice_04·Wind_02·Wind_04·FireIce_02, DT_StatItem, PetSystemRework.md | UE-MCP dry run, DA 7개 및 DT 12셀 저장·재조회, 16행의 태그 외 필드 보존, PetSynergy 등록 8개 확인. 저장값으로 세 계열 승강·교차 조건 대조. PetTest PIE 두 Pet 로드·시작 무기 미발동·종료 확인. 기존 격리 P06 자동화 1/1 통과. UE-MCP 지급 인수의 리플렉션 제약으로 실제 아이템 투입 후의 승강·효과는 PIE 미실행. 기존 Fire DA 보존. P06 IN_PROGRESS. |
| 2026-11-30 KST | P06 사용자 수동 검증·완료 | PetSystemRework.md | 사용자 테스트에서 시너지 적용 및 추가·제거에 따른 스탯 변화 정상 확인. 기존 빌드·자동화·에셋 저장값 검증과 합산하여 COMPLETED. 이번 갱신은 문서만 변경. |
| 2026-11-30 KST | P07/P08 계획 개편안 통합 | PetSystemRework.md | 공통 피격·효과 스냅샷, 상태이상 M00~M04 이전, A~H 사례, E 스킬 교체 및 검증 기준 반영. P07/P08 NOT_STARTED. 구현·에셋 변경·빌드·PIE 미실행. |
| 2026-11-30 KST | P07/P08 v5 기획 기준선 통합 | PetSystemRework.md | 확률 소유권·참조 그래프/Lease·피해 순서·장판/화상 계약·M00~M04·WFX-001~023 반영. P07/P08 NOT_STARTED. 구현·에셋 변경·빌드·PIE 미실행. |
| 2026-11-30 KST | [P07][M00] 착수 승인 | PetSystemRework.md | RunId=20261130_220306_KST_7c7b6a5. 동일 활성 세대의 사망 처리에서 처치 확정, 비동기 리소스 준비 → 완료 시 요청·대상 재검증 → 기존 동기 커밋을 M01 설계 계약으로 승인. P07 IN_PROGRESS. |
| 2026-11-30 KST | [P07][M00] 기준선 부분 검증 | PetSystemRework.md | RunId=20261130_220306_KST_7c7b6a5. 기존 UE 5.8.4 UBT 성공 기록·DA 5종 조회, 신규 BornToEndure.Pet 자동화 10/10 통과. PetTest 로그에서 직격 21, 화상 생성/갱신/DoT 2/1/6, 처치 보상 7, 시작 무기 2, 스탯 지급 2, Ice 상점 구매 1 확인. 사용자 Escape로 Computer Use 중단. 화상 자연 만료·레벨업 보상 지급·최종 PIE 종료/패키지 상태 미확인. M00 Gate 미충족, P07 IN_PROGRESS. 로그 3종은 승인한 CreatorTemp P07/M00의 RunId 폴더. |
| 2026-11-30 KST | [P07][M00] 기준선 기록 마감 | PetSystemRework.md | RunId=20261130_220306_KST_7c7b6a5. 회전된 원본 로그에서 마지막 PIE 종료, Pet 무기·타이머·대상 잔류 0, 추가 상점 구매 3건 확인. 상점 구매 누계 4건, 비용 합계 160, 마지막 잔액 395. 재접속한 PetTest는 PIE 비활성·미저장 패키지 0. 종료 직후 패키지, 같은 커밋의 PIE 화상 자연 만료·레벨업 보상 지급, 대표 부하·목표 하드웨어는 미확인. M00 Gate 통과 보류, P07 IN_PROGRESS. |
| 2026-11-30 KST | [P07][M01] A 공통 피격·결과 기록 구현 | CombatDamageEvent.h/.cpp, CombatHitResolver.h/.cpp, BaseEnemyCharacter.h/.cpp, BaseProjectile.cpp, PetDamageTests.cpp, PetSystemRework.md | RunId=20261130_222209_KST_7c7b6a5. M00 잔여 검증 이관 승인 반영. 기존 가상 TakeDamage 1회, 콜백 전 실피해 기록·동일 세대 사망 확정 후 처치 기록·기존 보상 유지. UE 5.8.4 UHT/UBT/링크 성공, Pet 자동화 11/11과 M00 동일 초기 진단 10개 확인. Computer Use 없이 UE-MCP PetTest PIE에서 Pet_01 시작 무기·등록·종료 정리와 미저장 패키지 0 확인. 웨이브 미시작으로 PetTest 전투 미실행, 피격 콜백 내 세대 교체 직접 재현 미실행. M01-B·C와 전체 M01 Gate 대기. |
| 2026-11-30 KST | [P07][M01] B1 공격 식별자와 스펙 분리 | CombatTypes.h, PetCombatComponent.cpp, BaseProjectile.cpp, CombatHitResolver.h/.cpp, FireWeapon.cpp, PetDamageTests.cpp, PetSystemRework.md | RunId=20261130_233803_KST_7c7b6a5. 기본 공격 Root·Proc·Cascade, 발사체 Instance, 대상별 AttackId를 분리하고 발사체 충돌 시 스펙을 로컬에 보존. UE 5.8.4 UHT/UBT/링크 및 최종 Pet 자동화 11/11 통과. 같은 루트·같은 적의 두 타격은 각각 29.70 적용, Instance·AttackId는 서로 다름. 이전 M01-A와 동일한 DT 초기화 진단 10개. Computer Use 없이 UE-MCP PetTest에서 Fire 시작 무기, Pet 등록·종료 정리·미저장 패키지 0 확인. PetTest 전투와 피해 콜백 중 재활성화 직접 재현은 미실행. M01-B2 및 C 별도 계획 승인 대기. |
| 2026-12-01 KST | [P07][M01] B2 공통 효과 실행·확률·파생 예산 | WeaponEffectTypes.h, WeaponEffectDataAsset.h/.cpp, PetWeaponItemDataAsset.h/.cpp, CombatTypes.h, CombatDamageEvent.h, CombatCascadeBudget.h/.cpp, RootAttackRuntimeState.h/.cpp, WeaponEffectExecutor.h/.cpp, CombatHitResolver.h/.cpp, BaseEnemyCharacter.h/.cpp, BaseProjectile.cpp, WeaponEffectTests.cpp, PetSystemRework.md | RunId=20261130_235923_KST_7c7b6a5. UE 5.8.4 Editor 빌드·링크 및 Pet 자동화 14/14 통과. 스냅샷 220 → 배율 적용 660 → Fire 저항 후 495, 면역 0, 동일 세대 처치 확정, 상태 단일 추첨, 성공·실패 캐시, 파생 한도와 공유 말단·순환 검증. 기존 DT 초기화 진단 10개 동일. Computer Use 없이 PetTest PIE 등록 1, Fire 시작 무기 지급, 종료 잔류 및 미저장 패키지 0 확인. PIE 실전 전투 미실행. 실제 무기 스냅샷·비동기 장착 준비·Lease는 M01-C, 운영 DA와 Burning 동작은 M02. |
| 2026-12-01 KST | [P07][M01] C1~C3 준비·지급·공격 연결 | WeaponEffectAssetPreloader.h/.cpp, WeaponEffectDataAsset.h/.cpp, PetItemComponent.h/.cpp, PetManagerComponent.h/.cpp, PetCompanionCharacter.h/.cpp, PlayerCharacter.cpp, DefaultPlayerController.h/.cpp, LevelUpRewardWidget.h/.cpp, PetAddAndRemoveDebugActor.cpp, PetItemDebugActor.cpp, PetCombatComponent.h/.cpp, BaseWeapon.h/.cpp, CombatTypes.h, BaseProjectile.h/.cpp, RootAttackRuntimeState.h/.cpp, WeaponEffectExecutor.cpp, WeaponEffectTests.cpp, PetSystemRework.md | RunId=20261201_005112_KST_7c7b6a5. UE 5.8.4 Editor UHT/UBT/링크, BornToEndure.Pet 17/17, 기존 DT 진단 10개 동일. 디스크 하위 DA 콜드 로드, 시작 Pet 비동기 등록, 이전 요청 및 제거된 Pet의 지급 차단, 실패 골드 복구·성공 통지 1회 확인. 무기 교체 후 실제 공격 스냅샷의 두 탄이 각각 66 피해, Wet 적용, 마지막 Lease 해제 및 무기 인스턴스 쿨다운 독립 확인. Computer Use 없이 UE-MCP PetTest에서 호환 스폰 등록 1, Fire 시작 무기, 종료 잔류 및 미저장 패키지 0 확인. PIE 상점·레벨업·실전 전투는 미실행. 운영 DA 이전/Burning은 M02, 폭발·장판 Gate는 M03. |
| 2026-12-01 KST | [P07][M00][M01][M02][M03][M04] 기획서 재점검 | PetSystemRework.md | [M00] 기록 마감·Gate 보류 근거는 CreatorTemp/BornToEndure/P07/M00/20261130_220306_KST_7c7b6a5/P07_M00_Baseline.log. [M01] 17/17 및 PIE 범위는 같은 P07 로그 루트의 M01/20261201_005112_KST_7c7b6a5/P07_M01_Validation.log. [M02] Fire 선행 이전·화상 주기와 보상 귀속, [M03] A/B 개별 인수, [M04] 참조 전수 검사·제거 후 회귀 순서를 명시했다. 이번 변경은 문서이며 신규 빌드·PIE는 미실행. |
| 2026-12-01 KST | [P07][M02] 다른 PC 재개 기준 작성 | PetSystemRework.md | 마지막 완료 M01-C3, 다음 M02-1. 운영 DA 이전 미착수. §18에 M02-1~4별 완료 증거, 소스 인계·검증 로그 위치·시험 이름·잔여 PIE를 기록했다. |
| 2026-12-01 KST | [P07][M02-1][M02-2] 원본 대조 및 Fire 이전 | LegacyFireWeaponFixture.h, PetLifecycleTests.cpp, PetItemStatTests.cpp, PetDamageTests.cpp, PetHealthTests.cpp, PetStatusEffectTests.cpp, PetSynergyTests.cpp, WeaponEffectTests.cpp, DA_Weapon_Fire_01.uasset, DA_WeaponEffect_ApplyBurning.uasset, PetSystemRework.md | RunId=20261201_154314_KST_aafd63d. 원본 5종 일치. Fire Burning 25%를 이전하고 디스크 재조회, Data Validation 2/2, 동일 입력 재실행 중복 0·재저장 0을 확인했다. 동기 테스트에는 메모리 Fire 사본을 연결했다. UE 5.8.4 Editor 증분 빌드·링크 성공. UE-MCP에서 비동기 테스트 3개가 대기 기한을 넘겨 UE 명령행 자동화로 재실행하여 17/17 통과, 운영 Fire 비동기 시작 무기 장착 성공 및 기존 DT 초기화 진단 10개 일치 확인. PIE 미실행. 다음 M02-3. |
| 2026-12-01 KST | [P07][M02-3] 운영 Fire 화상 회귀와 처치 귀속 | WeaponEffectTests.cpp, CombatStatusEffectComponent.h, PetSystemRework.md | RunId=20261201_161000_KST_aafd63d. UE 5.8.4 UHT·증분 컴파일·링크 통과. Fire 단독 1/1, Pet 전체 18/18, 기존 DT 초기화 진단 10개 일치. 실제 발사체 적중의 25% 단일 추첨, 구형·신규 화상 자연 만료, 같은 프레임 갱신 순서와 단일 피해를 확인했다. B 갱신 성공은 B, 실패는 A에게 DoT 처치 귀속. EXP +10·골드 +20 한 번, 적 재사용 후 지급 0. 사용자 Editor 종료 후 효과 DA blob이 `2f0ad00`으로 바뀐 것을 확인했다. 상태 참조와 빈 효과 목록은 M02-2 검증값과 일치했고, 이번 테스트 전후 두 DA의 blob은 동일했다. PIE·ImGui 미실행. 다음 M02-4. |
| 2026-12-01 KST | [P07][M02-4] Water·Ice 이전 및 운영 회귀 | LegacyFireWeaponFixture.h, PetLifecycleTests.cpp, PetItemStatTests.cpp, PetDamageTests.cpp, PetSynergyTests.cpp, WeaponEffectTests.cpp, DA_Weapon_Water_01.uasset, DA_Weapon_Ice_01.uasset, DA_WeaponEffect_ApplyWet.uasset, DA_WeaponEffect_ApplyFrostbite.uasset, PetSystemRework.md | RunId=20261201_162226_KST_aafd63d. UE 5.8.4 증분 빌드·링크, 운영 무기 1/1, Pet 자동화 19/19, Data Validation 4/4. Wet 50%, Frostbite 25% 디스크 재조회 및 재실행 중복 0. 원본 복구 blob Water `7bf36a0`, Ice `c44ae45`. 사용자 PetTest PIE·ImGui 조작 로그에서 Fire 화상, Water 상점 지급 1회·40골드 차감과 젖음, Ice 레벨업 지급 1회·골드 차감 0과 동상 확인. 종료 잔류·미저장 패키지 0. M02 통과, M03 재개. |
| 2026-12-02 KST | [P07][M03-B] 지속 장판 구현·시험 무기 연결 | WeaponAreaActor.h/.cpp, WeaponAreaSubsystem.h/.cpp, WeaponEffectDataAsset.h/.cpp, WeaponEffectExecutor.h/.cpp, CombatHitResolver.h, BaseProjectile.cpp, CombatStatusEffectComponent.h/.cpp, DebugImGuiComponent.h/.cpp, WeaponEffectTests.cpp, DA_WeaponEffect_Fire_Area_Test, DA_Weapon_Fire_Area_Test, DT_WeaponItem, PetSystemRework.md | RunId=20261202_023521_KST_9b067b8 (B1 자동화 종료). UE 5.8.4 Editor 빌드·링크 및 Pet 23/23 통과. DA 2개·DT 재로드와 Data Validation 3/3. 사용자 PetTest PIE 로그에서 지급 1회, 장판 Actor 3개, 장판 피해로 분류한 291건 및 Burning 생성 16건·갱신 41건, Lightning 교체 뒤 지속 피해, PIE 종료 시 장판 풀 참조 0을 확인했다. 실제 FX·판정 원, 장판별 자연 회수와 중첩 피해의 PIE 대조 및 부하 실측은 잔여. |
| 2026-12-02 KST | [P07][M04] 레거시 제거 전후 검증 | §18 M04 반영 파일 표의 C++·테스트, PetSystemRework.md | Weapon DA 7개 및 DT 7행 대조. 이관 누락·중복·검색된 BP 참조 0. 제거 전후 Pet 23/23 및 Data Validation 각각 18/18. 구형 필드·이중 적용 제거 후 UE 5.8.4 UHT·UBT·링크, Editor 재시작, Blueprint 17/17, 발사체 반복 100/100과 장판 재사용 100회 확인. M04 에셋 편집 0건. |
| 2026-12-02 KST | [P07][M04] 수동 테스트 인계 | PetSystemRework.md | MainLobby PIE 시작만 확인. 레벨 왕복·실전 효과·무기 교체·P01~P06 플레이 회귀 및 Win64 Shipping 패키징 대기. M04 Gate 보류, P07 IN_PROGRESS. 다음 작업은 §18 M04 미완료 테스트 완료와 결과 기록부터 진행. 이번 갱신은 기획안 기록만 반영. |
| 2026-12-02 KST | [P07][M04] PIE 검증 및 사용자 완료 판정 | PetSystemRework.md | 로비 왕복·시작 지급·상태이상·상점·전투·종료 정리의 확인 근거를 §18에 기록. FX·실제 판정 범위 포함 사용자 통과 판정. M04 통과, P07 COMPLETED. 세부 조건 및 관찰 오류는 추후 재검증. 다음 P08. |
| 2026-12-05 KST | [P08] 구현·검증 현황 및 재개 지점 정리 | PetSystemRework.md | 액티브 스킬 구현과 테스트 DA 저장, UE 5.8.4 빌드, Data Validation 7/7 및 6/6, 명령행 Pet 자동화 22/24 결과를 기록했다. P08은 IN_PROGRESS. `BT_Pet` 서비스 등록 여부와 키 확인부터 재개한다. 이번 갱신은 문서만 수정했다. |
| 2026-12-05 KST | [P08] 액티브 스킬 수정 및 사용자 인수 완료 | PetSystemRework.md | PowerShot 전용 발사체, PoisonBurst 중독 연결, HealingField의 추적 플레이어 기준 회복을 반영했다. UE 5.8.4 Editor 빌드, 관련 Data Validation 5/5, 스킬 정의 자동화 1/1 및 후속 Live Coding을 확인했다. 사용자 T1~T3와 최종 E 무기 해제·장판 종료 결과로 P08 COMPLETED. P07 회귀 실패 2건은 별도 추적. 다음 P09 개별·전체 전술. |
