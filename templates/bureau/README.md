# mygame

A starter [null0](https://notnull.games/null0) cart, in React (Bureau).

Press **Use this template** to make your own, then search the project for `mygame` and rename it to whatever your game is called.

## building

Everything is built inside docker, so you never install QuickJS and Bureau, baked into main.wasm yourself. All you need is [docker](https://docs.docker.com/get-started/get-docker/), plus [node](https://nodejs.org/) for the shortcuts below.

```sh
npm start
```

That builds `webroot/mygame.null0`, serves `webroot/`, and rebuilds whenever you edit something in `cart/`. To build once, without the server:

```sh
npm run build
```

Or call docker yourself:

```sh
rm -f webroot/mygame.null0
docker run --rm --user $(id -u):$(id -g) -v ./cart:/src -v ./webroot:/out ghcr.io/notnullgames/null0-cart-bureau:latest mygame
```

## writing your game

Your code is in `cart/main.tsx`. A cart implements the callbacks it cares about and the host skips the rest:

```tsx
export function update() {}
```

### React (Bureau) notes

- [Bureau](https://bureau.tubatuba.net/) is a UI kit for games: draw your UI with its [components](https://bureau.tubatuba.net/library.html) and `render()` it once. Bureau's own website and docs describe Hermes, live-reload and a C++ API - none of those are in a cart.
- The null0 API is plain globals, same as a JavaScript cart. What you draw in `update` goes under the UI. Without an `update`, the UI gets a black background.
- Mouse, touch and keyboard drive the UI on their own. For a gamepad, call `useGamepad()` and `useGamepadDriver(true)` (from `bureau/kit/input/useGamepad.ts`) in one component.
- On the native host, wasm is interpreted. Menus, shops and dialogs are fast, but a component that re-renders a lot of text every frame is not: draw things like scores and timers with `draw_text`.
- Only Bureau's Rathaus font is included, with latin characters. To use another face from its type styles, put the file at the path Bureau expects (like `fonts/IBMPlexSans-Regular.ttf`) next to `main.tsx`.
- To change colors, fonts and sizes, add a [`looks.ts`](https://github.com/explodi/bureau/blob/main/docs/integrating.md#your-own-looks) next to `main.tsx`.

Run `npm run bindings` to drop the current `null0.d.ts` into `cart/` for your editor. It is gitignored on purpose - fetch it again whenever you want, rather than letting a stale copy rot in your repo.

## docs

- [React (Bureau) carts](https://notnull.games/null0/languages/bureau) - the whole API, in React (Bureau)
- [Anatomy of a cart](https://notnull.games/null0/cart) - callbacks, input, distribution
- [API reference](https://notnull.games/null0/api)

## publishing

Two workflows come with this template:

- **Publish** builds the cart and deploys `webroot/` to github-pages on every push to `main`, so anyone can play your game in a browser without installing anything.
- **Release** attaches the cart *and* a standalone native game for every platform to any github release you create.

So each release of your game ships:

| asset | what it is |
| --- | --- |
| `mygame.null0` | the cart itself - play it in a browser, or with `null0 mygame.null0` |
| `mygame_linux_x86-64.zip` | a single native executable, nothing to install |
| `mygame_macos.zip` | the same, universal (Intel and Apple Silicon) |
| `mygame_windows_x64.zip` | the same, as `mygame.exe` |

### standalone games

The runtime mounts a zip appended to its own executable, so a standalone game is just the null0 runtime with your cart concatenated onto the end. The **Release** workflow does that for you, but it is one command by hand - grab a runtime from [null0 releases](https://github.com/notnullgames/null0/releases) and:

```sh
# linux or mac
cat null0 mygame.null0 > mygame && chmod +x mygame
```

```bat
REM windows
copy /b null0.exe+mygame.null0 mygame.exe
```

The result is an ordinary executable that needs no arguments and no null0 installed. Players who already have the runtime can still just run `null0 mygame.null0`.
