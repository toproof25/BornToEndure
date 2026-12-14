# Q06 — Prove second-system reuse and release isolation

## Objective and limits

Prove the same native profiles and evidence work for attack/damage, then verify release isolation. No new combat system, dashboard, general test framework or CI.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q05 output](Q05_Cutover.md), Q00 manifest and Docs/Systems/CombatWeaponsAndSkills.md for affected ownership. Requires reviewed cutover and coordinated incremental build, test and package access.

## Change targets

Extend the existing `BTEFeatureCombat` group in `Config/DefaultEngine.ini` and its independent expected set in `Scripts/QA/ExpectedTests.json`. Keep the existing hit result, damage lifecycle and projectile pool leaves and add the exact `WeaponEffectDispatch`, `WeaponAreaDamage` and `WeaponAttackLease` leaves. Reuse the existing assertions and fixtures in `PetDamageTests.cpp`, `WeaponEffectTests.cpp` and `WeaponEquipTestFixture.h`. Synchronize the testing and environment references, the combat system documentation, the QA phase index, and the Q05 and P09 handoffs.

Keep `BornToEndure.Pet.P07.FireBurningMigration` and `BornToEndure.Pet.P07.OperatingWeaponStatusMigration` required in both `Regression` and `Full`, with their existing code, expected values and selection scope. Preserve the original Q05 failure evidence and retry lineage. Defer detailed attack verification to follow-up attack-specific Automation and Functional Tests. See the [Q05 disposition](Q05_Cutover.md#progress-record).

Inspect both game and Editor target rules and module rules, `BornToEndure.uproject`, and `Config/DefaultGame.ini`. If the Shipping cook includes QA packages and the dependency audit confirms production content does not depend on them, add `/Game/Tests` to `DirectoriesToNeverCook` in `Config/DefaultGame.ini` and repeat the isolation checks. Production referencer changes require renewed approval for the exact targets. Preserve production StateTree and Pet Data Assets.

Second use case: run BornToEndure.Pet.P07.HitResult, BornToEndure.Pet.P03.DamageLifecycle and ProjectilePool, plus relevant WeaponEffectDispatch, WeaponAreaDamage, WeaponAttackLease and migration leaves. Keep effect-bearing data where required. Verify independent fixtures and real damage/pool release, not simulated result events. Share artifact/index/profile code by use; extract fixture logic only for two demonstrated compatible owners with separately approved exact files. Defer further maps/modules until a representative scenario needs them. Stage a clean Shipping package outside the repository's source inputs; use actual build/cook outputs, not Editor module type or test folder as proof.

## Acceptance and verification TODO

`Full` requires all 89 eligible leaves in the three established children, required assertions, and required cleanup. Either migration failure makes `Full` fail. Shipping isolation and smoke checks can proceed independently and produce their own evidence. Release acceptance and Q06 closure require a passing `Full` and the remaining Release and R3 evidence.

- [x] Build Win64 Development Editor and Game.
- [x] Run the six isolated-world Combat Feature leaves and reconcile exact membership and native outcomes.
- [x] Rerun both Migration leaves and compare their failures with the preserved Q05 report.
- [x] Verify compatible result comparison across different Q05 binaries and rejection across incompatible RHIs.
- [x] Execute and reconcile every required Full child and its outcomes.
- [x] Pass Full with all required assertions and cleanup. Both required migration tests passed after the data correction.
- [x] Build Win64 Shipping and inspect its receipt and generated `WITH_DEV_AUTOMATION_TESTS` and `WITH_EDITOR` defines.
- [x] Verify staged binaries and the cooked package inventory exclude the QA module, `/Game/Tests`, and the test-only probe and Blueprint. Record the cook and stage evidence.
- [ ] Validate production Pet Data Asset and StateTree loading in packaged gameplay.
- [x] Independently review available automation, coverage contracts and Shipping isolation evidence.
- [ ] Clear the R3 gate and accept Release after Full and the required attended checks pass.

**Manual / coordinated:** Run packaged gameplay smoke for launch/travel and needed player/input/HUD behavior using representative RHI; verify manual-debug behavior in its supported development environment. Performance remains separate until hardware, budget and workload are approved.

## Output contracts

Full and Release evidence by environment, second-system adoption record, measured gaps and final integrated review. New systems can add a leaf/group through the existing native extension procedure.

## Review and rollback

R3 final integrated review of coverage, attack/damage assertions, baseline comparison and actual Shipping/cook isolation before closure. Remove only new groups or incorrect cook exclusion under approval and retest both included production references and excluded QA references. Keep prior accepted evidence and baseline.

## Progress record

Approved on 2026-12-11 KST on `feat/pet-ai-system` at `b61317b` with the existing Q05 worktree changes. The Combat preset is expanded in inventory `Q06-Combat-2026-12-11`. Validation and review are tracked below and in [the index](INDEX.md).

- **Comparison contract:** A read-only comparison of the Q05 Normal RHI group import `20261210T163711810Z-Import-BTEFunctional-fafb5688` with the post-correction build run `20261210T165326160Z-BTEFunctional-17ddcc3f` reported 24 stable leaves and zero regressions. The module SHA-256 values differ between those runs. The same post-correction run compared with `20261210T162715856Z-BTEFunctional-e757db82` returned `nonComparable` on `environment.rhi`. These checks use retained Q05 runs and no baseline was promoted.
- **Development builds:** Win64 Development Editor and Game passed on UE 5.8.4 CL 58902052. The initial Editor link failed with `LNK1104` while an open Editor held the project DLLs. The retry after normal Editor shutdown succeeded.
- **Combat Feature:** `20261210T173235941Z-Feature-Combat-170089e1` ran all six expected leaves in NullRHI. All six passed with warnings. The native report includes invalid optional effect-ID warnings and the existing `WeaponAreaDamage` world-context warnings during teardown.
- **Migration rerun:** `20261210T173309507Z-ExplicitTests-8a7d64f2` ran both leaves and failed both. All 13 `FireBurningMigration` errors and the single `OperatingWeaponStatusMigration` error match the original Q05 raw report. The first fire tick expected cumulative damage `9.0` and observed `100.0`. The operating-weapon firing snapshot failed the hit-effect count assertion. The direct `retryOf` is `20261210T162438531Z-Regression-5886e811-AutomationLogic`. The inherited `firstFailure.runId` is `20261210T161552106Z-Regression-5141fa9c`.
- **Full failed:** `20261210T173343297Z-Full-9050c5d6` ran 89/89 leaves: 49 passed, 38 passed with warnings, and two failed. Its three child run IDs append `-AutomationLogic` (25 passed, 37 passed with warnings and the two migration failures), `-PIEGuards` (1/1 passed with warnings), and `-FunctionalL_PetCommands` (24/24 passed in Normal RHI with 24 verified assertion and cleanup terminal records). Direct `retryOf` is `20261210T162438531Z-Regression-5886e811`, with the same inherited first failure as above. Each leaf run has `Summary.json`, `index.json` and `Execution.log` under `Saved/QA/Runs/<RunId>/`. The Full parent has `Summary.json` and null report/log paths because it aggregates child artifacts. Release acceptance and Q06 closure remain open.
- **Shipping build passed:** Win64 Shipping UBT exited zero. The `Binaries/Win64/BornToEndure-Win64-Shipping.target` receipt has no `BornToEndurePetAITests` reference. Generated Shipping compile definitions set `WITH_DEV_AUTOMATION_TESTS=0`, `WITH_EDITOR=0`, and `UE_BUILD_SHIPPING=1`. The first cook stopped after `ShaderCompileWorker` exited unexpectedly with code `-1073741205`. The first log is retained in the external Q06 evidence directory.
- **Shipping cook and stage passed on retry:** UAT `BuildCookRun -platform=Win64 -clientconfig=Shipping -skipbuild -skipbuildeditor -cook -AdditionalCookerOptions=-noshaderworker -stage -pak -iostore -package` finished with exit code 0. Logs and staged outputs are under `C:/Users/Public/Documents/ESTsoft/CreatorTemp/BornToEndure-Q06-20261211-022725/`. `Shipping-initial.log` and `Shipping-retry.log` preserve both attempts and the absolute command paths. The staged Win64 launcher is `ShippingRetry/Stage/Windows/BornToEndure.exe`.
- **Native QA release isolation passed:** The staged Shipping binaries, stage manifests, `ShippingRetry/IoStoreInventory.csv`, `ShippingRetry/PakInventory.log`, and the cooked `ShippingRetry/Cooked/Windows/BornToEndure/Metadata/ReferencedSet.txt` yielded no `BornToEndurePetAITests`, `/Game/Tests`, `L_PetCommands`, `BP_FT_PetCommands`, or `ST_PetTransitionProbe` entries. The staged IoStore contains `/Game/Maps/MainLobby`, `/Game/AI/Pet/ST_PetCommand`, and `/Game/Data/Pets/DA_Pet_AI_Pilot`. The existing cook settings met the isolation condition and required no `Config/DefaultGame.ini` change. Package inclusion and runtime load are separate checks.
- **R3 reviewed, gate open:** A separate read-only reviewer reconciled the native groups and exact result sets, compared the preserved migration assertions and Q05 artifact hashes, reproduced the compatibility checks, and inspected the Shipping receipt, binaries and inventories. The staged Shipping executable SHA-256 matches the build output. No additional integration or QA isolation defect was observed in these checks. Full remains failed. Attended packaged start, travel, input, HUD, and the production Pet runtime checks are tracked separately. Q05 retains the prior attended Development PIE ImGui evidence.

### Migration data correction (2026-12-11 KST)

- The Editor confirmed that `/Game/Data/Status/DA_Status_Burning` used `FractionOfMaxHealth` with magnitude `1.0` in the effective periodic damage entry, while its legacy fallback already held `Fixed 5`. Changed the effective entry to `Fixed 5`, keeping the Fire element, 1-second interval, 5-second duration, single-stack refresh, and delayed first tick. Removed the 30% `DA_Status_Plague_Test_Plague` hit binding from `/Game/Data/Items/WeaponItems/FireWeaopnItems/DA_Weapon_Wind_01`. Both Wind arrays now read back empty. Both target packages saved and passed Editor data validation with zero warnings. The original `DT_WeaponItem` row and the Fire weapon's Burning status reference still resolve through their original paths.
- `20261211T074832037Z-ExplicitTests-fbbc4349` ran the two existing Migration IDs in NullRHI. Both succeeded with optional effect-ID warnings and zero errors. The first four Burning ticks each requested 5 damage and the natural expiry case ended with 24 attributed damage. Wind applied 30 direct damage with no effects and no proc draws. `retryOf=20261210T162438531Z-Regression-5886e811-AutomationLogic` and `firstFailure.runId=20261210T161552106Z-Regression-5141fa9c`. `CompareResults.ps1` reported two fixed leaves against the failed exact-ID comparison run `20261210T173309507Z-ExplicitTests-8a7d64f2`. No baseline was promoted.
- `20261211T074930966Z-Feature-Combat-4f676b4c` passed 6/6 with warnings. `20261211T075017258Z-ExplicitTests-5eee9ad2` passed all six status, weapon effect, explosion, and weapon preparation leaves, four clean and two with warnings. Each run retains `Summary.json`, `index.json`, and `Execution.log` under `Saved/QA/Runs/<RunId>/`.
- `20261211T075049320Z-Regression-5b698156` and `20261211T075314403Z-Full-976ce129` each ran the same 89 unique Q06 IDs. Each had 49 clean passes, 40 passes with warnings, and zero failures. In each profile, Automation Logic ran 64 leaves including both successful Migration tests, PIE Guards ran one leaf, and Normal RHI `L_PetCommands` ran 24 with a matching native assertion and cleanup pass for every actor. `Regression` retries `20261210T162438531Z-Regression-5886e811`, and `Full` retries `20261210T173343297Z-Full-9050c5d6`. Both retain `firstFailure.runId=20261210T161552106Z-Regression-5141fa9c`. The aggregate parents have `Summary.json` and null report and log paths by design. Their `-AutomationLogic`, `-PIEGuards`, and `-FunctionalL_PetCommands` children each retain `Summary.json`, `index.json`, and `Execution.log`.
- The Full comparison against the failed Q06 Full found two fixed and 87 stable leaves, with no regressions or ID changes. The Q05 parent Regression comparison was incompatible on the inventory revision and fixture contract. The new reports independently reconcile against the existing Q06 manifest. The test source and selection inputs were preserved. No new build or cook was needed for the Editor checks. The staged Shipping package predates these two asset saves. Shipping validation of the corrected assets, attended packaged checks, and final R3 and Release acceptance remain open.

### Structured evidence audit (2026-12-11 KST)

The corrected Regression and Full runs above each matched the current manifest by exact child ID set. Each native report set contained 89 unique successful leaves, including 40 with warnings. Child summaries record 64, 1 and 24 completions and the Functional child records passed assertions and cleanup. The Full run's recorded module DLL hashes, group configuration hash and manifest hash matched the audited files. The Full profile description in `ExpectedTests.json` still says 92; its executable child lists contain 89. This wording defect has no observed selection impact in either run.

The user confirmed normal operation of all existing L_PetCommands tests. This audit used retained JSON and recorded attended evidence. It did not rerun Pet scenarios, compare legacy routes, inspect raw logs or execute a corrected Shipping package. The final Release and R3 checks remain open.

### Corrected Shipping candidate and R3 checkpoint (2026-12-11 KST)

Win64 Shipping BuildCookRun completed with exit code 0 for the corrected worktree. Evidence root: `C:/Users/Public/Documents/ESTsoft/CreatorTemp/BornToEndure-R3-20261211T083135699Z/Resume/`. See `PackagingResult.json`, `IoStoreInventory.csv`, `PakInventory.csv` and the staged manifests. The first attempt exited 1 with a cook/stage directory layout mismatch. The subsequent Retry directory had partial cook output and no retained terminal verdict. The successful Resume run used its own platform-qualified cook directory and stage.

Both corrected ExportBundleData chunks have the same chunk IDs and different payloads from the earlier Shipping candidate. Burning changed from 603 to 602 bytes and Wind from 1313 to 1113 bytes, with different content hashes for each. The candidate includes MainLobby, DA_Pet_AI_Pilot and ST_PetCommand. No Q06 exclusion marker appeared in the IoStore or Pak inventories, stage manifests, cooked ReferencedSet or Shipping receipt. The staged Shipping executable SHA-256 matched the local build. The launcher started the staged Shipping executable and its game window responded.

The independent read-only review reconciled the retained 89-ID Full and Regression runs. The normal lobby selects a data-table row, and the documented production Test_01/02 assets use a Behavior Tree pending P09. A visible pet alone cannot identify the active executor. Attended lobby, travel, input and HUD had not yet been reported at that checkpoint. Runtime evidence must identify the StateTree-backed DA and successful initialization in packaged gameplay before final R3/Release sign-off. No raw Unreal logs were inspected.

### Attended Shipping smoke and starter identity

The user confirmed that the corrected Shipping candidate displayed the lobby, accepted a starter selection, entered gameplay, responded to movement input and displayed the HUD and pet normally. These attended smoke checks passed. The user subsequently identified this starter as Pet_02.

A read-only UE 5.8 Editor commandlet inspected the source DT_Pet rows and three Pet DAs. In the candidate evidence directory, `Route-20261211T113325074Z/Route.json` records that Pet_01 selects DA_Pet_AI_Pilot with the StateTree executor and ST_PetCommand, while Pet_02 selects DA_Pet_Test_02 with the BehaviorTree executor. `Labels.json` confirms both lobby labels equal the row IDs. The retained candidate IoStore inventory includes DT_Pet, the pilot and the tree. The earlier checkpoint described the executors on Test_01/02; DT_Pet overrides the assumed starter mapping for Pet_01.

LobbyPetEntryWidget displays the row name field and forwards the row identity. PetManagerComponent rolls back and destroys the starter if TryStartPetAI fails. On the pilot path PetCompanionAIController requires the configured tree to validate and the StateTree component to be running. Identifying Pet_01 as the persistently visible starter in this packaged run would therefore establish runtime load and start through the production path. The readback alone establishes the configuration. The independent integrated review accepted this criterion after reviewing the corrected package, attended smoke, row mapping and startup guards. The user deferred Shipping-specific verification during development. The attended Shipping smoke used Pet_02. Packaged Pet_01 StateTree load/start remains unverified and final Release/R3 acceptance is deferred until a release candidate needs it. Development work may continue with the native Development Editor workflow. Recheck candidate identity and affected evidence when resuming Release acceptance.
