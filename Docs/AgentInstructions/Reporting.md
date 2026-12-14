# Approval, progress and handoff

## A — Plan once

For a new system or major feature, analyze relevant code and design once. Present a concise scope for approval covering behavior, responsibilities, data ownership, object lifetime, shared interfaces, dependencies, phases, material risks, acceptance and affected docs. Identify affected areas and protected changes including project settings, plugins, modules and input. Specify exact asset targets, planned operations, supported backend, rollback and limitations for Editor work. Leave routine details open. Scale a small change to the decision needed.

Approval covers necessary related files, tests, builds, debugging, compatible fixes and documentation. Resume from the approved plan and current inputs. Preserve previous decisions, first failures and approvals. A written proposal alone grants no authority. For a material change present only the decision and its consequences.

## B–E — One record

Use the existing plan or progress section once. Record completed work and significant changes, affected build and test outcome, JSON path, unresolved risks, deferred checks and next task or resume point. Link evidence instead of copying it into indexes, reports or new plans. Keep approval separate. Use the highest evidenced state for the stated scope and revise it when inputs invalidate proof.

| State | Evidence |
|---|---|
| Implemented | Change present. Focused checks still incomplete or unsuccessful. |
| Focused-Tested | Applicable build and directly affected checks passed, including triggered early checks. |
| Integration-Tested | Functional group review, relevant regressions and actual gameplay passed. |
| Fully Validated | All required stabilization and closure criteria passed for the declared milestone. |

Leave pending work unclassified. Do not infer a group verdict from individual passes. Report material changes and observed outcomes in Korean, distinguish expected effects, limitations and unfinished checks. Include affected paths where useful, precise blockers and manual steps when needed. For Editor work distinguish connection, supported operations, execution, compile/save, readback and runtime. Keep a verification checklist only when requested or useful for handoff. Follow root response style.

## Coordination

Only with explicit user authorization for delegation, assign bounded ownership, objective, constraints, acceptance and evidence. Prefer isolated context and the smallest capable agent. No recursive delegation or ultra effort. Main agent owns architecture, integration and acceptance and verifies actual work. Check shared API, delegate, schema, lifetime, reflection and binding conflicts before parallel writes.

In Codex use explorer for focused tracing, general agents for assigned work or review, and only advisor (GPT-6.3 Astra, medium) for difficult technical consultation. Never use GPT-6.2 Astra. Report unavailable or mismatched advisor without substitution. Exploration, advice and review stay read-only. Give paths, evidence, uncertainties, trade-offs and findings by severity or state none. Review alone grants no fix authority. Test assignments exclude production edits unless explicitly included.
