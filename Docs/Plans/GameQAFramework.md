# BornToEndure — Pet QA Dashboard: 실행·결과 중심 개편

> **Status: Historical / Superseded.** This document describes the pre-Compact-v3 QA dashboard design. For current implementation contracts, scenario registration and verification procedures, see [Testing and Debugging](../Reference/TestingAndDebugging.md#named-native-pet-functional-tests-q01). Do not use historical layout values, identifiers or test inventories as current implementation requirements. On 2026-12-11 KST, Q05 superseded the automated dashboard with native Unreal QA. The original design record below is retained.

- 대상: UE5.8, 기존 Pet AI Functional Test.
- 범위: QA00 표시 계층 공통화 및 기존 Pet 연결. 다른 게임 시스템의 테스트 구현은 범위 제외.
- 기준: 직전 `BornToEndure_QA_PetDashboard.zip`의 실제 7개 파일. 로컬 최신 코드는 미확인 상태이므로 적용 시 diff/병합 필수.
- 상태: UI 집중형 개편 소스 제공. 모의 C++/실행 상태 검증 완료. 실제 Editor 빌드와 PIE 화면 검증 전.

## 1. 목적

Pet AI 테스트를 계속 추가하더라도 동일한 대시보드(색상, 여백, 정렬, 테이블, 버튼, 상세 정보)를 사용한다. 테스트 추가 시 변경되는 것은 실제 시나리오 구현·배치 및 표시 데이터이며 공통 UI는 변경하지 않는 것을 목표로 한다. 추후 다른 게임 시스템이 필요해질 때도 동일한 데이터 및 명령 계약을 활용한다. 지금은 새로운 테스트 모듈, 공격/피격/적/맵 테스트, 통합 QA 레벨, 영구 실행 이력, 별도 공통 Coordinator, Gauntlet을 만들지 않는다.

## 2. 이전 대시보드와의 차이

직전 패키지는 대시보드 전체를 공통 렌더러로 분리했지만 큰 Summary Cards, 중복 제목과 설명, 장식성 진행률 및 별도 Footer가 목록의 세로 공간을 차지했다. 좁은 레이아웃에서는 테스트와 상세 내용을 동시에 읽기 어려웠다. 또한 배치가 다음 테스트를 시작할 때 `SelectedIndex`를 덮어써 이전 실패를 검토하기 어려웠다.

이번 변경은 스타일 팔레트와 공통 Row/View/Action 계약을 유지하고 화면 밀도를 조절한다. 테스트 실행 로직은 변경하지 않는다. 현재 실행 대상 표시와 사용자 선택만 분리한다.

| 영역 | 변경 |
|---|---|
| 요약 | 대형 카드 제거. Latest 전체/성공/실패/미실행 수치와 추가 상태가 있을 때만 표시 |
| 배치 | 이번/마지막 배치 완료 수, 결과별 수치, 경과 시간, 얇은 완료율 바. 이전 결과와 분리. 배치가 없으면 미표시 |
| 현재 실행 | 실제 실행 Actor 우선, 배치 활성 대상 보조. 제목, 상태, 시간, 진행 상세, Inspect current |
| 목록 | 제목/상태/시간 3열, 제목 줄바꿈 및 원본 인덱스 기반 선택. Cleanup 실패는 별도 경고 |
| 상세 | 결과/진행 상세, 목적, 기대 결과, 사전조건 기본 표시. ID 등 기술 정보만 접기 |
| 레이아웃 | 콘텐츠 폭 880 논리 단위 이상 좌우(55:45), 좁으면 상하 및 스크롤 |
| 스타일 | 기존 다크 팔레트, WindowPadding 12×12, FramePadding 9×4, ItemSpacing 8×5, CellPadding 8×5, 기본 버튼 최소 28, 진행률 높이 7. 폰트 기준 확대 |

실행 중 다른 테스트를 선택해도 배치 진행으로 선택이 변경되지 않는다. Inspect current를 눌러 현재 실행 대상으로 이동할 수 있다. 필터가 해당 테스트를 숨기는 경우 상세에 경고하며 기존 Run Selected 제한을 유지한다. 단일 테스트가 아직 활성화되지 않은 구간에서 실행 Actor를 확인할 수 없으면 대기 상태를 표시하며, 임의의 테스트 결과를 생성하지 않는다.

```text
PetAIWorldScenario.* (기존 테스트, 변경 없음)
  -> GetScenarioStatus()
BornToEndurePetAITestsModule.cpp (Pet 전용 어댑터/실행 관리)
  -> FGameQADashboardRow / View (읽기 전용 표시)
GameQADashboard.cpp (공통 UI 렌더러)
  -> FGameQADashboardAction (버튼 요청 + 원본 인덱스)
BornToEndurePetAITestsModule.cpp
  -> ApplyDashboardAction -> 기존 큐 / OnWorldTickStart
```

## 3. 파일 구조

```text
Source/BornToEndurePetAITests/
  BornToEndurePetAITestsModule.cpp     # 수정: Pet 어댑터, 실행 관리 유지
  QA/
    GameQATestTypes.h                 # 변경 없음: 공통 상태/진단/집계
    GameQADashboardStyle.h            # 수정: 간격 압축, 카드 제거
    GameQADashboard.h                 # 수정: 현재 대상/선택 스크롤 상태
    GameQADashboard.cpp               # 수정: 실행·결과 중심 렌더링
    GameQATestTypesTests.cpp           # 변경 없음: 상태 규약 및 필터 검증
Docs/Plans/GameQAFramework.md          # 본 문서, 이전 광범위 로드맵 대체
```

기존 `PetAIWorldScenario.h/.cpp`, `PetStateTreeExecutionTests.cpp`, Automation Test 소스, `.Build.cs`, `.uproject`, BP, 레벨, StateTree, DataAsset은 이번 패키지에서 수정하지 않는다. 파일 6개와 문서 1개를 제공한다. 기존 모듈의 Private 내부 활용이 목표이며 다른 모듈 간 공유용 API를 아직 추가하지 않는다.

## 4. 공통 UI의 책임

`GameQADashboardStyle.h`: 기존 팔레트 및 폰트 크기에 따른 여백, RAII 스타일 복원, 버튼, Tooltip, 텍스트 도구. 대형 카드 및 사용하지 않는 장식용 섹션 헬퍼 제거.

`GameQADashboard.cpp`: 압축 요약, 배치 완료율, 현재 실행 표시, 기존 6개 제어 명령, 단계 및 상태 필터와 검색, 3열 테스트 테이블, 기본 펼침 상세 및 진단 복사. 렌더러는 Actor/World/FunctionalTesting API를 사용하지 않는다. 실행 대상 탐색은 기존 Pet 모듈에서 수행한다. `Clear Results`는 기존 `ClearDiagnostics` 명령을 그대로 사용한다.

`GameQADashboard.h`:
- `FGameQADashboardRow`: ActorName, ScenarioId, ShortId, Phase, Title, Purpose, Prerequisites, Expected, 공통 Diagnostic.
- `FGameQADashboardState`: 선택 인덱스, 마지막 상세 인덱스(스크롤 초기화), 필터, 검색 문자열. 패널마다 독립적으로 보유한다.
- `FGameQADashboardConfig`: 창 ID, 제목, 현재 맵/환경 표시, 빈 목록 문구, 입력 안내, Footer.
- `FGameQADashboardView`: 그리기 중 유효한 읽기 전용 행 포인터 및 배치 상태/오류 참조 및 현재 실행 대상 인덱스. 렌더러는 보유하거나 다음 프레임에 참조하지 않는다. 행 순서는 실행 배열과 일치해야 한다.
- `FGameQADashboardAction`: 명령 종류 및 선택 당시 원본 인덱스. 엔진 호출은 Pet 어댑터가 수행한다.

표시용 행을 `FTestEntry`가 상속하고, 선택/검색 상태를 `FTestPanel`이 상속한다. 대시보드는 한 프레임의 작은 포인터 배열만 생성하며 메타데이터 및 진단 문자열 전체를 복제하지 않는다. 필터가 실행 배열 순서를 변경하지 않는다. 버튼 요청은 Draw 종료 후 어댑터에 전달하고, 기존 World Tick이 실제 Actor/Runner를 제어한다.

## 5. 지금의 Pet 테스트 추가 절차

1. `PetAIWorldScenario.*`에서 신규 ScenarioId가 실제로 실행되도록 기존 패턴에 따라 시나리오 환경·행동·판정·Timeout·Cleanup을 구현한다. 이미 존재하는 테스트를 추가 배치하는 경우 신규 판정 코드는 불필요하다.
2. `/Game/Tests/PetAI/L_PetCommands`에 `BP_FT_PetCommands` 또는 기존 `APetCommandsFunctionalTest` 기반 Actor를 배치하고 올바른 ScenarioId 및 설정을 지정한다. 실행에 필요한 환경 및 에셋을 준비한다.
3. 필요하면 Pet 모듈의 `GetScenarioMeta()`에 해당 ID의 제목·목적·사전조건·기대 결과를 추가한다. 미등록 ID는 실제 ScenarioId를 제목으로 표시하고 기본 안내를 사용한다. `T07...`과 같은 형식은 P07 그룹으로 분류된다. 다른 형식은 Other로 분류된다.
4. 저장 후 PIE를 다시 실행한다. `DiscoverTests()`가 최초 패널 등록 시 배치 Actor를 탐색한다. 현재 세션 중 동적으로 생성된 Actor는 자동 재탐색하지 않는다.
5. 같은 공통 UI에서 Run Selected / Run All 등으로 검증한다. 공통 UI 파일을 수정하지 않는다. ID를 배치하는 것만으로 미구현 테스트 시나리오가 자동 생성되거나 성공하는 것은 아니다.

기존 ActorName 기반 실행 순서 및 목록 탐색을 유지한다. 현재 패널은 `L_PetCommands`의 Pet Functional Test 전용이며 월드 없는 C++ Automation Test를 목록에 추가하거나 실행하지 않는다.

## 6. 실제 적용 방법

- 로컬에서 `git status --short`, `git branch --show-current`를 확인한다. 현재 P07/P08 등의 추가 변경이 있으면 보존한다.
- ZIP을 별도 폴더에 압축 해제하고 프로젝트 루트(`D:\UnrealEngineProject\BornToEndure`)에 상대 경로대로 비교·병합한다. 이미 기존 QA00을 적용한 경우도 동일하게 비교한다. 직전 PetDashboard를 적용한 상태라면 변경된 소스 4개와 이 문서만 비교·병합하면 된다. 기존 원본에서 적용하는 경우 모든 QA 소스가 필요하다. 신규 시나리오/실행 로직은 병합해야 한다.
- Unreal Editor 종료 후 `BornToEndureEditor Win64 Development` 전체 빌드. 새로운 `.cpp`가 있으므로 Live Coding만으로 승인하지 않는다. 필요하면 프로젝트 파일을 재생성한다.
- Automation에서 `BornToEndure.QA.Foundation.StateContract`, `BornToEndure.QA.Foundation.DashboardFilter`가 등록되고 실행되는지 확인한다. 기존 Pet 관련 Automation 회귀 테스트도 실행한다.
- `L_PetCommands` PIE에서 실제 ImGui 검증. 기존 창 ID `###PetAI_SharedRunner`를 유지하므로 기존 ImGui ini에 작은 창 크기가 저장되어 있다면 수동 조정한다.

## 7. 검증 기준

| 항목 | 합격 조건 |
|---|---|
| 기존 시나리오 | 메타데이터 11개 및 로컬 추가 시나리오 보존, 실제 배치 Actor와 목록 일치 |
| Run Selected | 필터 이후에도 올바른 원본 인덱스의 테스트만 실행 |
| Run All | 기존 순서 및 새로운 배치 집계, 종료/Cleanup 확인 후 다음 실행 |
| Retry Failed | 실패/Timeout만 재실행, 필터는 실행 대상을 제한하지 않음 |
| Abort | 다음 테스트 시작 금지 |
| Reset / Clear | Reset은 진단 보존, Clear는 삭제 결과 재동기화 방지 |
| 새 테스트 추가 | 다음 PIE에서 UI 변경 없이 발견, 그룹/검색/상태 집계 동작 |
| UI | 640/800/1000/1280 창 너비, 제목 줄바꿈, 셀/버튼 간격, 한국어 렌더링 |
| 선택 보존 | 배치 실행 중 이전 실패 항목을 선택하면 다음 시험 시작 후에도 선택 유지 |
| 현재 실행 | 개별·배치 실행에서 실제 대상, 상태 및 시간 확인. Inspect current로 선택 이동 |
| 상세 | 목적/기대 결과/사전조건과 진단 표시, 미측정 Cleanup은 성공으로 표시하지 않음 |
| 집계 | 최신 결과와 현재 배치 구분, 실패/Timeout/Cleanup 실패를 구별, 0건 배치 바 숨김 |
| 스타일 격리 | 다른 ImGui 창의 스타일에 영향 없음 |
| PIE 수명 | 종료/재진입 시 패널 및 Delegate 정리 |

이번 패키지에서 실제 확인한 범위: 기존 모의 UE/ImGui 인터페이스를 이용한 C++17 컴파일 및 링크, 실행 상태/어댑터 회귀 11개 시나리오(기존 배치 순서와 선택 보존 조건 포함), 공통 상태 테스트 36개 단언, 공통 필터 테스트 13개 단언 통과. 기존 모듈과 diff 비교 결과 World Tick의 변경은 선택 인덱스 자동 이동 제거에 한정되며, 나머지 모듈 변경은 현재 실행 대상의 표시용 탐색이다. 실제 UE5.8 설치 헤더, 빌드, Functional Test 실행, DPI/한국어 및 화면 캡처는 미검증이다. 모의 테스트의 UI 함수는 실제 화면을 렌더링하지 않는다.

기존 공통 배치 소유권/활성화 감시/Cleanup 계약의 한계는 이번 UI 개편으로 해결된 것이 아니다. 좁거나 낮은 창에서는 스크롤이 필요할 수 있다. 기존 ImGui ini의 창 크기는 유지하며 최초 크기만 1100×700으로 변경한다. 실제 플러그인 헤더와 API 호환성을 빌드에서 확인한다.

## 8. 추후 확장 원칙 (현재 작업 아님)

다른 시스템이 필요해지면 해당 테스트 Runner 및 어댑터만 작성하고 같은 Row/View/Action 계약을 사용한다. 공통 디자인을 변경할 필요가 없다. 새 시스템이 별도 UE 모듈에 있어야 할 경우에만 공통 UI 모듈 또는 공유 소스 구조로 옮기는 작업과 모듈 의존성/API export를 검토한다. 기존 Pet UCLASS의 경로는 함부로 바꾸지 않는다. 여러 레벨을 통합 실행하거나 결과를 영구 저장하는 작업은 필요성이 확인될 때 별도로 설계한다. 공통화되지 않은 배치 소유권/활성화 감시/Cleanup 계약의 기존 한계는 이번 UI 분리에서 해결한 것으로 간주하지 않는다.

**완료 기준:** 지금은 Pet에만 적용하고 기존 시험의 판정·실행이 보존되며 새 Pet 시나리오를 추가해도 대시보드 렌더러를 수정할 필요가 없어야 한다.
