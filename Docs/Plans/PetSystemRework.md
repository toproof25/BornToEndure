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
| `UPetCombatComponent` / 기존 `UActorComponent` | 장착 무기 Actor·풀 등록 수명, 발사당 공격 스냅샷, 타이머/대상/Focus, 무기 트리거 평가, 자동 스킬 실행·쿨타임·취소. AI/UI는 요청을 보내고 Combat이 최종 안전 조건을 검증한다. |
| `APetCompanionAIController` / 기존 `AAIController` | Possess/초기화 양쪽에서 호출할 준비 게이트, BlackBoard·BT 시작/정지, 현재 전술 명령/세대와 유효 대상·목적지 검증. 행동은 BT·Combat의 파생 상태. Blackboard는 실행용 반영본. |
| `UElementCombatComponent` / 기존 `UActorComponent` | 대상의 속성 저항과 공통 피해 수치 계산을 재사용. Enemy는 DA/DT의 기존 값, Pet은 Pet DA의 선택적 저항 맵. 회복은 별도 Health 경로. |
| `UCombatStatusEffectComponent` / 신규 `UActorComponent` | Enemy/Pet의 효과별 활성 인스턴스와 틱/만료, 소스·대상 세대·스택·정리. 독립 액터에 같은 수명 규칙을 적용하고 반복 Delegate를 줄인다. 느려짐 등 실제 변경은 대상이 제공하는 기존 스탯/이동 계약을 통해 적용한다. |
| `UPetActiveSkillDataAsset` / 신규 `UDataAsset` | Payload 종류, 평가·범위·시전·쿨타임, 피해/회복/버프 설정. 작고 고정된 실행 종류는 C++에서 처리한다. Pet DA와 시너지 DA가 참조하는 읽기 전용 정의. |
| `ABaseEnemyCharacter`, 무기, 발사체, 풀 | Enemy가 현재 HP·활성 세대·사망 처리와 RowName 통계를 소유. 무기/발사체는 공격 실행과 히트 전달. 풀은 활성화·반환만 담당하고 효과·전리품 선택은 각 소유자가 담당한다. |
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
| 상태이상 | PetCombat 안에서만 관리하면 적·풀 대상에 피해 만료와 조절 규칙이 흩어진다. 대상별 StatusEffectComponent 하나를 도입한다. 상태 설정은 첫 버전에는 기존 DA/DT 및 구조체에서 제공하고 공통 효과 DA나 Subsystem은 보류한다. |
| 액티브 | 별도 SkillComponent나 GAS는 이 규모의 1슬롯과 기존 Provider 경로에 관리 지점을 추가한다. Combat이 스킬 슬롯, 시전 snapshot/세대, `ReadyAt`을 보유. AI BT Service가 후보를 평가. 시전 채택 시 쿨타임이 시작되고 교체·취소 후에도 `ReadyAt` 보존이라는 정책을 권장한다. |
| 전술·BT | 전술 Component 신설은 Controller와 Blackboard 간 중복 상태가 늘어난다. Controller가 일회성 명령도 소유. 기존 `BT_Pet`/ `BB_Pet` 이름과 Follow 경로를 유지한 채 Recall 우선 분기와 Guard/Focus 조건을 확장한다. 에디터의 실제 노드 편집·저장은 BT Editor로 진행할 수 있다. |
| 제거 | 현재 삭제 승인 후보 없음. `Component/PetManager`, `AI/Pet/BTService_DetectEnemy`, `BTTask_MoveToAttackPosition`, `UPetProjectileItemDataAsset` 및 기존 provider/테스트 자산은 장기 후보. C++ 호출, BP 참조·파생, 독립 PIE 테스트를 조사한 별도 단계에서만 삭제 판단. 기존 Stat DA·Lightning/Wind 상품과 ID는 보존한다. |

### 데이터·수명·이벤트 흐름

1. Manager의 스폰 → Character의 명시적 DA/Owner/Providers/시작 무기 초기화 → Manager 등록 → Controller가 BB의 `OwnerActor`를 준비 → BT 시작 → Added. 배치 Pet은 DA/Owner를 어떻게 공급하는지 맵별로 조사하고, 확인된 공급 후 동일 게이트를 통과한다.
2. Item 준비·검증 → 인스턴스/무기 스냅샷 반영 → source batch/유효 시너지 반영 → 상태가 일치한 후 Stat·Item/Manager/UI 알림. 재진입은 커밋 범위에서 방지한다. 구 무기의 해제 뒤에도 진행 중 발사체에 필요한 payload는 동일 발사 스냅샷으로 보존한다.
3. BT 후보 → Combat 기본타/스킬 검증 → Weapon/Projectile 혹은 direct/area → 수신 Actor의 피해·팀·저항·HP → 결과 이벤트 → 출처 귀속·proc·기존 적 보상. 풀 적의 세대와 현재 활성 여부를 대상 snapshot에 포함한다. 동일 히트·사망은 한 번만 확정하며 다른 세대에 tick이나 on-kill 콜백이 적용되지 않는다.
4. Downed 우선 적용 → 이동/BT/Focus/basic/cast 취소 → HP/생명 이벤트 → UI/Anim. Manager/Item/잠재적 시너지 상태는 유지. 제거·EndPlay는 해제 경로로서 시전·공격·효과 timer/handler, weapon pool lease, BB 대상과 UI 구독을 정리한다.
5. 소유 UObject와 가동 중 정의는 `UPROPERTY(TObjectPtr/컨테이너)` 등 GC 추적되는 멤버에 둔다. 비소유 대상·구독 소유자·풀 세대의 Actor는 약한 참조로 두고 콜백에 세대/유효성을 확인한다. `FStreamableHandle`은 콜백 수명과 취소를 관리한다. 시너지는 공유 AssetManager 자산을 Pet 하나의 종료 때 전역 Unload하지 않는다. Blueprint 공개 기존 심볼과 BindWidget은 유지한다. 게임 스레드의 재진입을 시험하며 네트워크 복제는 별도 요구사항이다.

## 5. 전체 파일·애셋 변경 목록

아래 인덱스는 예정 범위다. 단계 표에서 구체적인 함수·필드·애셋을 확인한다. 디렉터리 집합은 명시된 파일 이름의 `.h` 및 `.cpp`를 뜻한다. 신규 패키지 이름은 단계 승인 때 정하며 기존 패키지와 충돌 여부를 검사한다.

| 작업 | 파일·애셋 | Phase |
|---|---|---|
| ADD | `S/Data/CombatDamageEvent.h`, `S/Data/CombatStatusEffectTypes.h`, `S/Component/CombatStatusEffectComponent.{h,cpp}`, `S/Data/PetActiveSkillDataAsset.h`, `S/Data/PetTacticTypes.h`, `S/AI/Pet/BTService_PetActiveSkill.{h,cpp}` | P03, P05, P08, P09 |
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
| P07 | 무기 특수 효과 | 기능 | P05, P06 | NOT_STARTED | 공격·적중·처치 트리거와 연쇄 한도. |
| P08 | AI 고유 액티브·시너지 교체 | 기능 | P05, P06 | NOT_STARTED | 자동 사용, 취소, 교체 후 쿨타임 유지. |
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

### P07 — 무기 특수 효과

**목적·상태** — 선택적 무기 효과와 공격·적중·처치 트리거. 기능, P05/P06, 최초 NOT_STARTED.

**기존 → 목표** — 현재 무기 DA에는 발사체·FX 등만 있고 실행 가능한 proc 설정은 없다. 장착/시너지로 결정된 무기 프로필과 공격당 snapshot으로 선택 효과를 실행한다. 기본 무기는 빈 목록으로 동일 동작한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| MODIFY | `S/Data/PetWeaponItemDataAsset.h`, `S/Data/CombatTypes.h`, `S/Data/CombatDamageEvent.h` | `FWeaponProcSpec`, 트리거/결과/source 스냅샷 | 선택 데이터, 확률·발동 한도·Child marking | 무한 연쇄 차단 |
| MODIFY | `S/Component/PetCombatComponent.{h,cpp}`, `S/Component/PetItemComponent.{h,cpp}`, `S/Data/PetSynergyDataAsset.h` | 유효 무기/공격 override, 트리거 평가, 일시 modifier 정리 | 지원 효과 종류의 실행, 우선순위 | 시너지와 무기 효과 연결 |
| MODIFY | `S/Item/Projectile/BulletProjectile.{h,cpp}`, `S/Character/Enemy/BaseEnemyCharacter.{h,cpp}` | hit/kill 결과 전달 | 확정한 hit·death에만 트리거, 공격 원천 검증 | 중복 처치·보상 방지 |
| REUSE | `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Fire_01`, `BP_BulletProjectile`, `DA_Synergy_Test_Fire` | 빈 proc default와 전투 테스트 | 실전 값은 미확정. fixture에 효과만 제공 | 기존 무기 호환 |

**C++ 명세** — `FWeaponProcSpec`: `FName EffectId`, `EWeaponProcTrigger`(AttackCommitted/HitConfirmed/EnemyKilled), `EWeaponProcAction`(ExtraStrike/ApplyStatus/AreaDamage/TimedStatModifier), `float Chance=0.f`, 범위 cm/피해/시간 초/상태 spec/Stat modifiers 데이터. 무기 DA에는 `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TArray<FWeaponProcSpec> ProcEffects` 빈 기본값. 시너지에는 기존 무기 정의를 공유 변경하지 않고 유효 공격 속성/프로필·스탯 payload를 하나의 typed override로 표현. `void EvaluateWeaponProcs(EWeaponProcTrigger, const FCombatDamageContext&, const FCombatHitResult&)`; `FCombatHitResult`는 현재 세대/실제 HP 차감/치명 확정과 hit 대상. Enemy가 kill 결과를 확정하고 활성 세대 guard 뒤 기존 보상을 한 번 발행한다. 발사체 직접 hit 처리와 on-kill 결과는 동일 공격 ID와 타깃 세대로 중복 방지한다. Enemy가 동기 pooled 반환하기 전에 필요한 위치와 kill 결과를 값 복사한다.

공격 commit에서 추가 사격, 공격 시 일시 버프. Hit에서 상태 및 area. Kill에는 같은 action 집합 중 승인된 효과. Child 공격과 DoT에는 `bCanTriggerWeaponProc=false`와 무계승 정책. 공격 ID/효과/대상 기준 상한 및 Area 대상 수 제한, 정렬과 팀 필터. Pet Remove·Downed에서 신규 proc 차단. 일시 버프는 스택 정책과 `FGuid` Source로 만료·무기 변경·종료 시 해제. 테스트 RNG는 시드 고정. 추가 모듈 없음.

**에디터 명세** — Weapon DA Class와 projectile 기본값을 P03 계약에 맞춰 확인. 기존 DA 수정 없이 테스트 fixture로 가능한 기본 시험을 먼저 하고 콘텐츠 proc/우선순위는 구체화 후 승인. 필요한 항목별 edit/readback schema 확인.

**절차** — ① 결과/스냅샷 필드와 실행 후 이벤트를 연결한다. ② Combat에 트리거별 데이터 검증과 연쇄 차단을 작성한다. ③ 상태·area·스탯 Source 실행을 기존 경로에 연결한다. ④ 빈 무기와 공격/히트/처치 특정 효과를 각각 비교한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| 트리거·확률 | Editor Build + 자동화, 확률 0/1 및 고정 seed | 기본타 성공/실패, 적중/빗나감, kill, 무기 교체 중 hit | 지정 이벤트에서만 정확한 횟수. 빈 효과 무기 기준 피해 유지. |
| 연쇄·정리 | PIE, ExtraStrike/Area/DoT+Kill, 2 Pet | 피해로 2차 사망, 버프 만료, Remove/Downed/풀 재사용 | root budget, 아군 피해 0, 구 Source·콜백 누수 0. 무한 실행, 동일 kill 보상 재발행은 실패. |
| 시너지 해제 | 자동화, 두 후보 우선순위, 같은 무기 | 위 tier·아래 tier 활성 후 제거, 발사 중 교체 | 다음 발사부터 제안 override 반영/복원, in-flight snapshot 고정. |

**위험·복구** — Hit callback 안에서 풀 재사용될 수 있으므로 Actor 포인터만으로 ID를 구성하지 않는다. P07 트리거·데이터만 복구해 P03/05/06을 각각 확인. **완료** — 각 트리거·효과·재귀 상한·교체·기존 피해와 보상이 검증됨.

### P08 — AI 고유 액티브·시너지 교체

**목적·상태** — Pet당 고유 스킬 한 슬롯, AI 자동 사용, 안정 쿨타임·취소. 기능, P05/P06, 최초 NOT_STARTED.

**기존 → 목표** — 기본타와 별도인 스킬 정의를 Pet DA에 두고, BT가 적·아군 적합성을 판단하며 Combat이 시전 결정·실행한다. Fire/Poison 단계로 스킬을 변경해도 활성 슬롯 `ReadyAt`을 유지한다.

| 작업 | 파일/애셋 | 수정 대상 | 작업 내용 | 이유 |
|---|---|---|---|---|
| ADD | `S/Data/PetActiveSkillDataAsset.h` | `UPetActiveSkillDataAsset` | 피해/회복/버프/상태 스킬 데이터와 순수 검증 | Pet 고유 정의 재사용 |
| MODIFY | `S/Data/PetBaseDataAsset.h`, `S/Data/PetSynergyDataAsset.h`, `S/Component/PetItemComponent.{h,cpp}` | `DefaultActiveSkill`, 원본 자격, 승자 override/Pet trait | 유효 스킬 결정, 강화·교체 해제 | 업그레이드와 복구 |
| MODIFY | `S/Character/Pet/PetCompanionCharacter.{h,cpp}`, `S/Component/PetCombatComponent.{h,cpp}` | 초기 정의, `CanUseActiveSkill`, `TryUseActiveSkill`, cast/cooldown/취소 및 알림 | 실행 책임·세대·Downed·전술 guard | AI 중복 실행 방지 |
| ADD | `S/AI/Pet/BTService_PetActiveSkill.{h,cpp}` | `TickNode`, 아군/적 후보 평가 | 사용 기회와 후보만 선택 | BT 선택과 실행 분리 |
| MODIFY | `/Game/AI/Pet/BT_Pet`, `/Game/Data/Pets/DA_Pet_Test_01`, `DA_Pet_Test_02` | root service·기본 스킬 참조 | 자동 평가 및 초기 콘텐츠 | 두 Pet의 차이 확인 |
| ADD | 스킬 DA 및 Fire 5/10·Poison 5 예시 tier DA | 내용 및 패키지명은 단계 승인 시 지정 | Fireball/상위 2종, AoE Heal→Poison, Lightning/광역 버프 픽스처 | 확정 디자인 표현력 검증 |

**C++ 명세** — 신규 `UDataAsset`의 `UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)`에 `FName SkillId`, 실행 enum(DirectDamage/AreaDamage/AreaHeal/AreaBuff), 범위/반경 cm, `float CastSeconds`, `CooldownSeconds`, magnitude, single Element, 상태/버프 payload, 아군 HP threshold. 기본 skill은 Pet DA의 nullable soft reference. 예시별 유형으로 단일 적 Fireball, 범위 전격, 범위 아군 회복 및 버프, 범위 독 피해/상태. Lightning 예시는 피해 baseline Normal과 VFX로 표현하거나 신규 Lightning 저항 속성 확장 승인 뒤 사용한다. 시너지 DA는 조건 `PetRowName`/기본 SkillId, 대체 soft reference 또는 승인 필드 강화(사거리·배율), `SupportTargetPolicy` 등 Pet 고유 특성 override. 후보 판단은 활성 티어/선순위. 준비된 대상 스킬 DA를 `UPROPERTY(Transient)`로 소유. 로드 실패의 안전 기본은 정상 기존 skill; 결과가 늦으면 cast 중 snapshot을 보존한다.

Combat public native `bool CanUseActiveSkill(const FCombatTargetRef& Target) const`, `bool TryUseActiveSkill(const FCombatTargetRef& Target)`, `void CancelActiveSkill()`, `float GetActiveSkillCooldownRemaining() const`. private `double ActiveSkillReadyAt=0.0`, `FTimerHandle ActiveSkillCastTimer`, `uint32 ActiveSkillCastGeneration=0`, cast 중 strong definition 및 value payload. `OnActiveSkillChanged(FName)`, `OnActiveSkillCastChanged(FName,bool)`. Try 시작 시 cooldown/준비/Alive/전술/범위/적·아군 검사 후 cast를 승인하고 ReadyAt 설정. 성공 cast 완료 직전 대상·대상 세대·전술 다시 검사. 취소/시너지 변경 후 ReadyAt 보존. 시전 중 기본 타이머 발사를 멈추고 끝나면 같은 조건 검증 후 재개. 지원 스킬은 Manager 소유의 Alive 아군을 우선 사용하고 Player 회복 계약이 없으면 Pet만 지원한다. AoE 제한·PC/Pet 팀·사거리·HP 검증은 Combat에서 반복. Pet 특성의 선택 입력을 support evaluator에 반영한다. 공격 스킬과 DoT는 P03/P05 직접 경로. 새 모듈 없음.

**에디터 명세** — BT의 root 기존 Radar 다음에 전용 Service를 배치하고 간격/필수 키를 읽어 설정. 읽기 분석은 UE-MCP로 가능, Behavior Tree Editor 수동 연결·저장. DA 참조는 임의 추정 없이 실제 이름/필드를 Change Plan으로 승인. Skill Cast 시각 동기화는 P11. 클립이 없어도 C++ timing으로 P08 검증.

**절차** — ① 스킬 DA와 전술-neutral 유효 스킬 슬롯/시전 상태를 추가한다. ② 시너지 tier resolver를 활성 스킬에 연결한다. ③ 서비스와 BT 설정, 테스트 스킬 DA 및 기본 Pet 참조를 준비한다. ④ 교체·취소·팀·시전 중 입력 경계를 검증한다.

| 목적 | 환경·사전 조건 | 절차 | 기대·실패 판정 |
|---|---|---|---|
| AI 자동 사용 | Editor Build, BT 저장 readback, PIE, 적/아군 fixture | 사거리 밖/안, 쿨다운, 체력 부족·가득, 기본타 중 시전 | 유효 상황에서만 자동 사용 1회. 기본타 타이머, heal/buff/area 팀 보호. |
| 시너지 교체 | 자동화 + PIE, Fire 4/5/10 및 Poison 5 힐 Pet | cast 또는 cooldown 도중 tier 승강, 원본 아닌 Pet 비교 | 구성 결정표와 일치, 진행 cast snapshot 유지, ReadyAt 동일·권한 있는 스킬만 교체. |
| 취소 및 수명 | PIE, cast 중 Downed/제거/타깃 반환, 정상 재시전 | 각 사건 뒤 원래 실행 시간 경과 | 구 피해/회복/버프 없음, 새 활성 대상/쿨다운 일관. |

**위험·복구** — BT 서비스 순서 또는 실패 시 기본타 동작을 관측한다. P08 클래스·asset refs·BT Service 한 덩어리 복구, P05/P06 smoke. **완료** — 자동 사용과 교체·취소·쿨타임·기존 AI 회귀가 검증됨.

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

- **자동화** — P02 Stat/소스/실패 원자성, P03 저항/활성 세대, P05 스택/만료, P06 tier diff, P07 deterministic random/한도, P08 슬롯 쿨다운, P09 명령 우선순위를 고정 입력으로 검증한다. `S/Tests/` 아래 신규 테스트는 해당 단계 Change Plan에 파일별 승인. P01 수명 자동화와 P02 계약 자동화를 추가·실행하며 단계별 결과는 해당 절에 기록한다.
- **PIE/기능 회귀** — P00 기준선과 동일한 MainLobby→PetTest에서 두 종 및 동일 종 두 Actor, Guard가 필요한 장애물/NavMesh, 유효/무효 일반 Actor, Enemy pooled wave를 사용. 개별 UI 검증과 실제 전투 상호작용을 구분. 각 레벨업/상점 지급의 선택·Gold·Stat과 동일 적의 보상 이벤트 수를 기록한다.
- **진입점 보호** — C++ 컴파일·UHT 결과, 각 수정 WBP/AnimBP의 Editor compile과 저장/재열기, BT/BB의 키 타입/관찰/Abort, 실제 UI 입력/포커스/PIE를 각각 기록한다. 테스트하지 않은 범위를 장부에서 표시하고 실패나 미검증으로 남은 필수 조건은 COMPLETED 불가.
- **성능** — P00의 설정과 구간을 동일하게 맞추고 P11에서 BT 서비스/Navigation 요청, 활성 발사체/풀/타이머/상태, 게임 스레드 및 반복 종료 후 잔류를 수집한다. 프레임 기준·하드웨어·표본 수와 승인 허용치를 같이 기록하며 측정 전에는 개선 수치를 주장하지 않는다. P05에서 이관된 실제 맵 PIE에서는 다수 대상에 상태이상을 동시·분산 적용하고 프레임당 타이머 콜백·피해 호출 횟수와 게임 스레드 시간을 비교한다.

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
| P03/P04 | 기존 Lightning/Wind 상품의 Normal 기본 적응, 속성 보너스의 10~50 단위, 환경 kill 보상, 방어 곡선 및 다운 후 in-flight 공격 | 데이터 표본과 피해 fixture 비교. 기본안은 이미 발사된 피해 유지, Downed/제거 후 신규 실행·proc 금지. 초기 Poison/Bleed 상품 추가 및 적 타깃 우선권 승인. |
| P04 | 부활 규칙 | 명시적 추후 설계. 이번 단계는 Downed 유지 계약·테스트. |
| P05/P06 | Burning/Wet/Frostbite/Poisoned/Bleeding 실수치·기간·중첩·원천 공유, 시험용 +999와 실전 tier 충돌 | fixture 검증 후 콘텐츠 값 승인. Wet 연쇄 반응 등 구체 기능은 새 설계 승인. |
| P07/P08 | 확률·대상 수 상한, 실제 스킬 배치·data 우선순위, 스킬 취소 시 쿨타임 소비, Player 회복·버프 여부 | 솔로 플레이와 다중 Pet fixture에서 비교. Fire/Poison 예시 및 슬롯 보존은 요구사항에 포함. |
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
