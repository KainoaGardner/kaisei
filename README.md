# Kaisei

A modular shader composition framework for creating and managing GPU-accelerated visual effects. Compose complex effects by chaining together reusable shader modules, with built-in support for Hyprland and a standalone preview application.

## Features

- **Modular shader system** — define self-contained effects as TOML + GLSL modules
- **Preset composition** — chain modules together into presets with per-module parameter overrides
- **Multi-pass rendering** — automatically manages framebuffers for complex multi-stage pipelines
- **Hyprland integration** — apply effects directly to the Hyprland window manager with hot-reload support
- **Preview application** — render presets on images in a real-time GLFW window
- **CLI interface** — manage modules, presets, and integrations from the terminal

## Dependencies

- CMake 3.20+
- C++23 capable compiler
- OpenGL 4.5+ or OpenGL ES 3.2
- GLFW3
- spdlog
- pkg-config
- Hyprland headers *(optional, for Hyprland plugin)*

## Building

```bash
mkdir build && cd build
cmake ..
cmake --build .
cmake --install .
```

The default install prefix is `~/.local`. To change it:

```bash
cmake -DCMAKE_INSTALL_PREFIX=/usr ..
```

### CMake Options

| Option | Default | Description |
|---|---|---|
| `KAISEI_BUILD_TESTS` | ON | Build the test suite |
| `KAISEI_INSTALL_MODULES` | ON | Install built-in shader modules |
| `KAISEI_ENABLE_VULKAN` | OFF | Enable Vulkan backend (future) |

## Usage

### Modules

Modules are individual shader effects defined by a TOML metadata file and a GLSL fragment shader.

```bash
kaisei module list                   # List available modules
kaisei module list --tag blur        # Filter by tag
kaisei module info <name>            # Show module details
kaisei module create                 # Create a new module template
kaisei module delete <name>          # Delete a module
kaisei module export <name>          # Export a module for sharing
kaisei module import <file>          # Import a module
kaisei module compile-shader <name>  # Validate shader syntax
```

### Presets

Presets are ordered chains of modules with optional parameter overrides.

```bash
kaisei preset create <name>          # Create a new preset
kaisei preset delete <name>          # Delete a preset
kaisei preset list                   # List all presets
kaisei preset show <name>            # Show preset composition
kaisei preset add <preset> <module>  # Add a module to a preset
kaisei preset remove <preset> <idx>  # Remove a module from a preset
kaisei preset move <preset> <from> <to>  # Reorder modules
kaisei preset select <name>          # Set the active preset
kaisei preset unselect               # Clear the active preset
kaisei preset next                   # Cycle to the next preset
kaisei preset prev                   # Cycle to the previous preset
kaisei preset export <name>          # Export a preset
kaisei preset import <file>          # Import a preset
```

### Preview

```bash
kaisei preview start <image>         # Preview the active preset on an image
kaisei preview preview <preset> <image>  # Preview a specific preset on an image
```

### Hyprland

```bash
kaisei hyprland on                   # Enable the Hyprland effect
kaisei hyprland off                  # Disable the Hyprland effect
kaisei hyprland toggle               # Toggle the effect on/off
kaisei hyprland status               # Check integration status
kaisei hyprland reload               # Hot-reload effects from disk
```

### Global Flags

```bash
kaisei --verbose    # Enable debug logging
kaisei reload       # Reload all modules and presets from disk
```

## Configuration

Kaisei looks for modules and presets in:

- `/usr/share/kaisei/modules` and `/usr/share/kaisei/presets`
- `~/.config/kaisei/modules` and `~/.config/kaisei/presets`

The active preset is persisted to `~/.local/share/kaisei/current_preset`.

The Hyprland plugin is installed to `~/.local/share/hyprland/plugins/kaisei.so`.

## Project Structure

```
kaisei/
├── src/
│   ├── core/          # Module/preset loading and registry
│   ├── backend/       # OpenGL backend and shader preprocessor
│   ├── renderer/      # Multi-pass rendering pipeline
│   ├── cli/           # CLI commands and integrations
│   ├── integration/
│   │   ├── preview/   # Standalone GLFW preview window
│   │   └── hyprland/  # Hyprland plugin
│   └── utils/         # Formatting and shader error display
├── shaders/           # Built-in GLSL shaders
├── examples/          # Example images and presets
└── third_party/       # Vendored dependencies (GLAD)
```

## Automatic Uniforms

The following uniforms are automatically injected into every shader pass:

| Uniform | Type | Description |
|---|---|---|
| `time` | `float` | Elapsed seconds since start |
| `frame` | `int` | Current frame count |
| `mouse` | `vec2` | Mouse position |
| `mouseButtons` | `int` | Mouse button state bitmask |
| `seed` | `float` | Random seed per frame |
| `inputSize` | `vec2` | Input texture dimensions |
| `outputSize` | `vec2` | Output texture dimensions |
