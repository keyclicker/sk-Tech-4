# sk-Tech-4: engine modernization roadmap

## Vision

Transform id Tech 4 into a modern, portable, general-purpose game engine
with its own identity and development trajectory, following a lineage
similar to Quake → GoldSrc.

The project should produce two significant outcomes:

1. A modernized, backward-compatible id Tech 4.
2. A new, independently evolving descendant, free to replace subsystems
   and break compatibility when justified.

Stages 1–2 modernize id Tech 4 while preserving its original soul.
Stages 3–5 build its successor.

Preserve the completed state of each stage with a dedicated Git tag.

## Stage 1: engine foundation

### Repository cleanup

- Flatten the repository structure, removing unnecessary nesting such
  as `neo/`.
- Replace legacy build systems and IDE project files with CMake.
- Remove obsolete platform implementations.
- Remove legacy Maya integration and other obsolete DCC integrations.
  Blender will be our primary content creation tool.
- Remove obsolete utilities, dependencies, generated files, and other
  unnecessary baggage.
- Retain useful development tools and anything required for
  compatibility testing.
- Preserve licensing and attribution.
- Keep the repository tidy, engine-focused, and easy to navigate.

### Rendering

- Replace the legacy OpenGL renderer with WebGPU.
- Additionally, keep OpenGL for compatibility.
- Design the rendering architecture to accommodate independent Vulkan,
  Metal, and other backends in the future.
- Implement only WebGPU for now.
- For native platforms, rely on WebGPU implementations such as wgpu
  for translation to native graphics APIs. This may remain the permanent
  solution.

### Platform

- Target WebAssembly and web browsers first.
- Implement the platform layer required to run the engine in a browser.
- Maintain portability through clean platform abstractions.
- Keep future native desktop support in mind.

### Compatibility and preservation

- Preserve the original engine architecture wherever practical.
- Avoid unnecessary subsystem rewrites.
- Maintain compatibility with existing Doom 3 games, mods, maps, and
  assets wherever feasible.
- Use existing content as a regression-testing baseline.
- Retain FPS-specific functionality for now.

### Milestones

- First milestone: render an existing Doom 3 map in a browser using
  WebGPU and WebAssembly.
- Final milestone: establish a functional id Tech 4 running on the
  modern rendering and platform infrastructure.

Git tag: `stage-1-foundation`

## Stage 2: codebase modernization

Modernize the implementation while preserving the engine's original
architecture, behavior, and identity.

- Systematically migrate legacy code to modern C++23, following
  Scott Meyers' principles and embracing newer language features.
- Introduce strict linting, formatting, and static analysis.
- Fix bugs, undefined behavior, and memory safety issues.
- Improve naming, readability, documentation, and consistency.
- Simplify unnecessarily complicated implementations.
- Remove dead code and obsolete workarounds.
- Improve test coverage and developer experience.
- Preserve existing functionality and backward compatibility.
- Avoid fundamental architectural changes and subsystem replacements.

### Preservation milestone

At this point, we should have the original engine's soul running on
modern technology, with a clean, modern, maintainable codebase.

Preserve this version as the definitive modernized id Tech 4 before
beginning substantial architectural divergence.

Git tag: `stage-2-modernized-idtech4`

## Stage 3: developer tooling and editor

### Agent-friendly development

Treat AI agents as first-class users of the engine.

Build a comprehensive CLI before developing the graphical editor.

Support programmatic workflows for:

- Project creation and management.
- Building and running games.
- Asset management and processing.
- Scene inspection and manipulation.
- Automated testing and debugging.
- Machine-readable input and output.

Share underlying engine APIs between the CLI, editor, and automation
tools.

### Editor

Build a modern, engine-powered editor inspired by Unreal Engine, Unity,
Godot, and Blender.

Follow Blender's approach to an integrated, GPU-rendered user interface.

- Support both desktop and self-hosted web versions.
- Provide a consistent experience across platforms.
- Build our own UI toolkit from scratch.
- Do not use external GUI frameworks.
- Render the UI through WebGPU using the same GPU device, context, and
  rendering infrastructure as the engine.
- Support multiple embedded scene viewports.

### Modularity

- Maintain clear module boundaries between the engine, editor, UI
  toolkit, and rendering infrastructure.
- Keep the editor substantially independent from the engine runtime.
- Keep the UI toolkit independent from editor-specific functionality
  and the engine's scene renderer.
- Allow the engine to build and run without the editor.
- Design the UI toolkit for potential reuse in games, debugging tools,
  and standalone applications.

Git tag: `stage-3-editor`

## Stage 4: architectural evolution

Develop the engine's independent identity and evolve it into a
general-purpose game engine.

- Reconsider fundamental architectural decisions.
- Redesign or replace entire subsystems where justified.
- Remove legacy constraints.
- Improve modularity, extensibility, and maintainability.
- Gradually decouple FPS-specific functionality from the engine.
- Remove FPS-specific functionality if it becomes unnecessary.
- Allow intentional backward-incompatible changes.

Backward compatibility with id Tech 4 is no longer a primary constraint.
The modernized original engine remains available through its Git tag.

Git tag: `stage-4-evolution`

## Stage 5: modern graphics

Advance the renderer toward contemporary game engine capabilities.

Determine the specific rendering features and techniques once the
foundation is stable.

Git tag: `stage-5-graphics`

This is the current planned endpoint, with room for further development.

## Engineering principles

Apply these from day one, regardless of the current stage.

- Write all new code in modern C++23, following Scott Meyers' principles
  and embracing newer language features.
- Maintain portability and graphics backend independence.
- Prefer incremental, working, testable milestones.
- Keep abstractions purposeful and avoid speculative complexity.
- Design functionality for programmatic access alongside human
  interaction.
- Keep the repository clean and focused.
- Preserve the original engine's strengths while allowing the project
  to evolve independently.

## Development workflow

- Divide each stage into manageable, independently reviewable changes.
- Maintain a working engine throughout development wherever practical.
- Establish and validate completion criteria for each stage.
- Create a Git tag upon successful completion of every stage.
- Keep each tagged version independently buildable and documented.
- Avoid prematurely implementing features belonging to later stages.

Before the Stage 2 preservation tag, prioritize fidelity and
compatibility. After it, prioritize the quality of the new engine.
