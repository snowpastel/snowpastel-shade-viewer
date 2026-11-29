# SweetFX Sepia trial

- Original: CeeJayDK/SweetFX, commit `93ddf39b357f5da534ed6d34ba4ec8cc7dcfa361`, `Shaders/SweetFX/Sepia.fx`.
- Original copyright: Copyright (c) 2014 CeeJayDK. MIT license; full upstream text retained in `LICENSE`.
- SnowPastel compatibility additions: Copyright (c) 2026 SnowPastel Shade Viewer contributors. Also under the MIT terms in `LICENSE`.
- `upstream/Sepia.fx` is the unmodified downloaded original. `adapted/Sepia.fx` is a compatibility adaptation, **not** an unmodified ReShade FX compatibility claim.
- `TintPass` is unchanged. Fixed upstream Tint, a COLOR-only shader input/vertex shim, expanded annotation, incoming-alpha wrapper, and disabled mip generation are described by `sepia-adaptation.patch` and `provenance.json`.
- No upstream ReShade.fxh, UI header, external images, LUT, or preset is bundled in this trial. The shim is independent SnowPastel code.
