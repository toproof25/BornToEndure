# BornToEndure — Adaptive Mermaid diagrams

Apply when diagrams are requested or useful under the root diagram rule, including diagrams in project documentation.

## Diagrams — adaptive Mermaid

- Omit Mermaid for simple edits unless requested; favor for nontrivial behavior/ownership/flow/states when helpful. One if clear; split if needed. Honor explicit include/omit requests.
- Prefer `flowchart TD`; use `flowchart LR` if clearer or requested. Flowcharts for branches, sequence diagrams for calls/delegates, state diagrams for transitions.
- Show relevant current/proposed/confirmed paths; mark proposals/unverified behavior. Static relationships ≠ runtime proof. Show material guards/failures; no invented relationships/order as fact.
- Nodes: actions/responsibilities; edges: data/conditions/events. Korean user labels, English `Docs/` labels. Exact DT/DA/class identifiers and kinds when useful. Check syntax; do not rely on color alone.
- Place diagrams near their explanations and before closing. Supplement, never replace, scope disclosure, API contracts and verification evidence.
