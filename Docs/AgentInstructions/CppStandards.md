# BornToEndure — C++ and Unreal implementation

Apply when planning, authoring, editing or reviewing native C++ (including code comments, logging and native contracts). Follow root approval and scope rules.

## Project coding standard

- Follow [Epic C++ Coding Standard](https://dev.epicgames.com/documentation/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine) and `.editorconfig` (C++: UTF-8 BOM, CRLF, 4-column tabs).

## C++ naming and readability

- Unreal prefixes: `U` UObject, `A` Actor, `F` struct, `E` enum, `I` interface, `T` template, `S` Slate; `b` for bools. Descriptive PascalCase; no unrelated API renames.
- Group declarations by purpose/access (`public`/`protected`/`private`); one blank line between logical groups, not indiscriminately.
- Separate function stages (guards, lookup, mutation, notification) with blank lines; locals near first use.
- Allman braces for functions/all control blocks, including single-statement branches. Prefer small intention-revealing functions; no unrelated formatting.

## Headers and documentation

- Each touched/new `.h`/`.cpp`: verify filename-matching `@file` and Korean `@brief` explaining file purpose/central responsibility. Add/update only if missing/inaccurate; retain copyrights; no `@brief` change logs.
- Focused JavaDoc `/** ... */` for nontrivial methods, complex fields/structs/contracts: intent, constraints/units, results/failures; `@param`, `@return`, `@note`, `@warning` where helpful.
- Caller-facing contract once at header declaration; implementation rationale beside `.cpp` logic. Sync comments; no obvious-statement comments.
- Adding/changing C++ logic: actively use concise Korean `//` comments at meaningful stage boundaries.
- Consider actual guards, dependency lookup, validation, initialization/mutation, delegate notification, finalization in multi-stage functions; no forced comments in self-explanatory functions.
- Prefer short noun/action labels, not polite prose: `// Pet 준비 상태 확인`, `// 리소스 및 시작 무기 검증`, `// Delegate 바인딩 및 Stat 초기화`, `// 준비 상태 확정`.
- Match logic (not “Mesh 설정” for load/validation).
- One per logical group, not every line/`if`/`return`; no redundant function names, obvious syntax, filler or count targets. Retain accurate/update stale comments.

## UE_LOG

- New/edited class-method logs start with `[ExactClassName]` followed by concise Korean text, e.g. `UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 상품 표시 실패"));`.
- Use suitable severity/category and diagnostic identifiers. Outside class methods use clear module/function prefix. No unrelated log reformatting.

## UE5.8 / UMG correctness

- Verify UHT/reflection macros, `*.generated.h`, includes/forward declarations and module dependencies. Check APIs against installed project UE5.8, not newer releases.
- Respect UObject ownership/GC, nullability, weak/strong references, actor/widget lifetime, timers, duplicate delegate binding, unbinding and reentrancy.
- Distinguish `NativeOnInitialized`, `NativeConstruct`, `NativeDestruct` and explicit widget reinitialization. Preserve Blueprint APIs, `BindWidget` names, assets and DataTable IDs unless approved.
- Keep gameplay state changes and purchase/reward validation outside display widgets; reuse existing components and handle success/failure. Require measurements for performance claims.
