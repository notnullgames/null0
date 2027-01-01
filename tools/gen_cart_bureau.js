// This will generate what a Bureau (React) cart needs from the API.
//
// Its runtime is the js carts' generated quickjs-cart.c, for the API itself,
// plus a hand-written harness (tools/docker/bureau-cart/main.cpp), which gets
// its own use of the API and the cart's callbacks from null0.hpp + callbacks.hpp
import { writeFile } from 'node:fs/promises'
import { getApi } from './utils.js'
import { tsDefinitions } from './ts_definitions.js'

const { enums, structs, callbacks, ...api } = await getApi()

const GENERATED = '// GENERATED FILE - do not edit by hand. See tools/gen_cart_bureau.js'

// host functions the harness draws with. null0.h is C only, so it can't use that
const used = ['clear', 'draw_rectangle']

// callbacks the UI listens to, before the cart gets them: main.cpp has a
// ui_<name> for each
const ui = ['buttonDown', 'buttonUp', 'keyDown', 'keyUp', 'mouseDown', 'mouseUp', 'mouseMoved']

const cTypes = { void: 'void', bool: 'bool', i32: 'int32_t', u32: 'uint32_t', f32: 'float', u8: 'uint8_t' }
const toJs = { bool: 'JS_NewBool', i32: 'JS_NewInt32', u32: 'JS_NewUint32', f32: 'JS_NewFloat64' }

const lookup = (map, type, where) => {
  if (!map[type]) {
    throw new Error(`gen_cart_bureau.js: no mapping for ${type} (${where})`)
  }
  return map[type]
}

const flatApi = Object.assign({}, ...Object.values(api))

// structs that cross the boundary in `used`
const usedStructs = [...new Set(used.flatMap((name) => Object.values(flatApi[name]?.args || {})))].filter((type) => structs[type])

const argTypes = { ...cTypes }
for (const name of usedStructs) {
  argTypes[name] = name
}

const hpp = [GENERATED, '', '#pragma once', '', '#include <stdint.h>', '']

for (const [name, { description, enums: entries }] of Object.entries(enums)) {
  hpp.push(`// ${description}`, `enum ${name} {`, ...Object.entries(entries).map(([key, value]) => `  ${key} = ${value},`), '};', '')
}

for (const name of usedStructs) {
  hpp.push(`// ${structs[name].description}`, `struct ${name} {`, ...Object.entries(structs[name].members).map(([key, type]) => `  ${lookup(cTypes, type, name)} ${key};`), '};', '')
}

for (const name of used) {
  const fn = flatApi[name]
  if (!fn) {
    throw new Error(`gen_cart_bureau.js: main.cpp uses ${name}, but it is not in api/`)
  }
  const args = Object.entries(fn.args).map(([arg, type]) => `${lookup(argTypes, type, name)} ${arg}`)
  hpp.push(`// ${fn.description}`, `extern "C" __attribute__((import_module("null0"), import_name("${name}"))) ${lookup(argTypes, fn.returns, name)} ${name}(${args.join(', ')});`, '')
}

await writeFile('tools/docker/bureau-cart/null0.hpp', hpp.join('\n'))

// CALLBACKS

for (const name of ui) {
  if (!callbacks[name]) {
    throw new Error(`gen_cart_bureau.js: main.cpp has ui_${name}, but it is not in api/callbacks.yml`)
  }
}

// an enum arrives as its int value
const scalar = (type) => (enums[type] ? 'i32' : type)

const cbs = [GENERATED, '', "// the host's callbacks, for the UI and then for what main.tsx exports. load,", '// update and unload are in main.cpp, which includes this last', '', '#pragma once', '']

for (const [name, { args, description }] of Object.entries(callbacks)) {
  const params = Object.entries(args).map(([arg, type]) => `${lookup(cTypes, scalar(type), name)} ${arg}`)
  const values = Object.entries(args).map(([arg, type]) => `${lookup(toJs, scalar(type), name)}(ctx, ${arg})`)
  cbs.push(`// ${description}`, `extern "C" __attribute__((export_name("${name}"))) void ${name}(${params.join(', ')}) {`)
  if (ui.includes(name)) {
    cbs.push(`  ui_${name}(${Object.keys(args).join(', ')});`)
  }
  cbs.push(`  call_cart("${name}", {${values.join(', ')}});`, '}', '')
}

await writeFile('tools/docker/bureau-cart/callbacks.hpp', cbs.join('\n'))

// EDITOR DEFINITIONS

await writeFile('carts/bureau/null0.d.ts', tsDefinitions({ generator: 'tools/gen_cart_bureau.js', file: 'main.tsx', lang: 'tsx' }))

// without lib.dom, same as carts/js/jsconfig.json: a cart is not a web page
await writeFile(
  'carts/bureau/tsconfig.json',
  JSON.stringify(
    {
      compilerOptions: {
        target: 'es2022',
        module: 'esnext',
        moduleResolution: 'bundler',
        lib: ['es2022'],
        types: [],
        jsx: 'react-jsx',
        jsxImportSource: 'bureau',
        strict: true,
        noEmit: true
      },
      include: ['*.ts', '*.tsx']
    },
    null,
    2
  ) + '\n'
)
