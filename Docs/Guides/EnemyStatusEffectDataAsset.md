# 적 상태이상 Data Asset 가이드

상태이상 정의 Data Asset(`UCombatStatusEffectDataAsset`)은 상태가 얼마나 오래 유지되고, 적용 중 어떤 피해와 스탯 보정을 주는지 정의한다. 무기나 폭발의 `OnHitEffects` 바인딩에서 부여 조건과 확률을 설정한다.

## Editor에서 만들기

1. Content Browser의 `/Game/Data/Status`에서 **Data Asset**을 만들고 클래스 **CombatStatusEffectDataAsset**을 선택한다. 이름은 기존 에셋과 동일한 `DA_Status_<이름>` 형식을 사용한다.
2. 에셋을 열어 `Display Name`과 `Description`에 표시용 이름과 설명을 입력한다.
3. `Effect Spec`에서 상태 태그, 지속 시간, 중첩 상한, 재적용 정책을 지정한다.
4. `Effects`에 항목을 추가하고 **Periodic Damage** 또는 **Stat Modifier**를 선택한다. 한 상태에 여러 항목을 넣을 수 있으며 모두 같은 지속 시간과 재적용 정책을 공유한다.
5. 무기나 폭발에 연결할 때는 상태 적용 효과 Data Asset(`UStatusWeaponEffectDataAsset`)의 `StatusDefinition`에 이 에셋을 지정한다. 무기나 폭발의 `OnHitEffects` 바인딩에서 해당 효과와 `Trigger`, `Chance`, `ProcScope`를 설정한다. `OnHitConfirmed`는 적중이 접수된 경우, `OnDamageApplied`는 실제 피해가 0보다 큰 경우에 판정한다.

## 공통 옵션

| 옵션 | 입력과 동작 |
|---|---|
| `StatusTag` | `Combat.Status` 아래의 태그를 선택한다. 같은 적에게 적용된 상태는 이 태그로 식별한다. |
| `DurationSeconds` | 상태 전체가 유지되는 시간(초). 기본값 `0`은 유효하지 않으므로 생성 시 양수를 지정한다. |
| `MaxStacks` | 중첩 상한. 기본값은 `1`이며 `AddUpToCap`에서 중첩 수를 제한한다. |
| `StackPolicy` | 이미 활성화된 같은 태그를 다시 받았을 때의 동작을 정한다. 기본값은 `Ignore`다. |
| `Effects` | `TArray<FInstancedStruct>`. 각 항목에서 주기 피해 또는 스탯 보정을 선택한다. |

| 재적용 정책 | 동작 |
|---|---|
| `Ignore` | 활성 상태에 대한 재적용을 거부한다. 기존 중첩 수와 만료 시각을 유지한다. |
| `Refresh` | 중첩 수를 유지하고 재적용 시점부터 지속 시간을 다시 계산한다. |
| `AddUpToCap` | 상한까지 중첩을 1씩 올리고 만료 시각을 갱신한다. 상한에 도달한 뒤에도 만료 시각은 갱신한다. |

갱신할 때 각 피해 항목의 다음 실행 시각과 누적 실행 횟수는 유지한다. 같은 태그가 활성 상태일 때 다른 정의를 전달하면 정의 충돌로 재적용을 거부한다.

## Periodic Damage

항목의 `Damage`를 펼쳐 설정한다. 피해 항목마다 간격과 실행 횟수를 따로 관리한다.

| 옵션 | 입력과 동작 |
|---|---|
| `bEnabled` | 기본값은 꺼짐이다. 주기 피해를 적용하려면 켠다. |
| `Mode` | `Fixed`는 고정 피해량, `FractionOfMaxHealth`는 적용 또는 갱신 시점의 대상 최대 HP에 대한 비율이다. |
| `Magnitude` | 양수를 입력한다. `Fixed`에서 `5`는 기본 피해 5, 최대 HP 비율에서 `0.01`은 1%다. 비율의 상한은 `1`이다. 중첩 시 기본 피해량에 중첩 수를 곱한다. |
| `IntervalSeconds` | 피해 간격(초). 기본값은 `1`, 최솟값은 `0.001`이다. |
| `MaxExecutions` | 항목별 실행 횟수 상한. 기본값 `0`은 횟수 제한 없이 상태가 만료될 때까지 실행한다. |
| `bExecuteOnApply` | 켜면 최초 부여 후 다음 틱에 첫 피해를 처리한다. 기본값인 꺼짐에서는 첫 간격이 지난 뒤 처리한다. |
| `Element` | 피해 속성. 지정할 경우 `Combat.Element` 아래의 태그를 선택한다. 실제 피해는 적의 기존 속성 저항 계산을 거친다. |

피해 시각과 상태 만료 시각이 같으면 만료를 먼저 처리한다. 예를 들어 지속 시간 5초, 간격 1초, 첫 피해 즉시 옵션 꺼짐이면 만료 전 피해는 최대 4회다.

## Stat Modifier

| 옵션 | 입력과 동작 |
|---|---|
| `Stat` | `MoveSpeed`, `AttackPower`, `Defense`, `AttackSpeed` 중 하나를 고른다. 기본값은 `MoveSpeed`다. |
| `Mode` | `Fixed`는 기본값에 수치를 더하고, `Fraction`은 비율을 적용한다. 기본값은 `Fixed`다. |
| `Magnitude` | 기본값은 `0`이다. 음수는 감소, 양수는 증가다. 이동속도에서 `Fixed = -50`은 50 cm/s 감소, `Fraction = -0.2`는 20% 감소를 뜻한다. |

활성 상태가 바뀌면 기본 스탯에서 다시 계산한다. 항목 수치에 해당 상태의 중첩 수를 반영한 뒤 고정 증감을 합산하고 각 비율 배율을 곱한다. 예를 들어 기본 이동속도 300 cm/s에 고정 `+50`과 비율 `-0.2`가 있으면 최종 이동속도는 `(300 + 50) × 0.8 = 280 cm/s`다. 감소율로 최종 스탯이 음수가 되는 경우 하한은 0이다.

현재 적의 이동속도는 `CharacterMovement.MaxWalkSpeed`에 반영한다. 공격력·방어력·공격속도는 상태이상에 따른 기준값, 증감량, 계산값을 로그에 출력한다.

## 설정 예시와 기존 에셋

| 만들려는 상태 | 설정 예시 |
|---|---|
| 주기 피해 | 지속 시간 5초. **Periodic Damage** 한 항목에 `bEnabled` 켜짐, `Fixed`, 피해량 `5`, 간격 `1`, `Combat.Element.Fire`를 지정한다. |
| 주기 피해와 이동속도 감소 | 지속 시간 8초. **Periodic Damage**에 `bEnabled` 켜짐, `FractionOfMaxHealth`, 비율 `0.01`, 간격 `1`을 지정하고, **Stat Modifier**에 `MoveSpeed / Fraction / -0.1`을 추가한다. |
| 표식만 부여 | 태그와 지속 시간만 지정하고 `Effects`를 비워 둔다. 젖음처럼 피해나 스탯 보정이 없는 상태에 사용한다. |

기존 에셋에서 `Effects`가 비어 있으면 저장된 `PeriodicDamage`와 `MoveSpeed`를 사용한다. 배열에 항목이 하나라도 있으면 배열에 있는 항목만 사용하므로, 기존 에셋을 이전할 때는 유지할 효과를 모두 배열에 넣는다.

## 적에게 적용되는 흐름

```mermaid
flowchart TD
    A["무기·폭발 적중 이후 상태이상 발동 판정"] -->|"성공"| B["적의 TryApplyStatusEffects에서 대상 확인"]
    B --> C["상태 컴포넌트가 상태 태그와 효과 등록·갱신"]
    C --> D["예약된 주기마다 기존 TakeDamage 호출"]
    C --> E["이동속도 반영 및 나머지 스탯 계산 로그"]
    C --> F["만료·효과 정리·풀 반환"]
    F --> G["피해 예약 정리 및 남은 상태로 이동속도 재계산"]
```

관련 구현은 [상태 정의](../../Source/BornToEndure/Data/CombatStatusEffectTypes.h), [발동 판정](../../Source/BornToEndure/Combat/WeaponEffectExecutor.cpp), [상태 등록과 예약](../../Source/BornToEndure/Component/CombatStatusEffectComponent.cpp), [적의 효과 반영](../../Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp)에서 확인할 수 있다.
