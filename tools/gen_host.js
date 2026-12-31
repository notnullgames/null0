import { writeFile } from 'node:fs/promises'
import { indent, getApi } from './utils.js'

const out = ['#include "host_header.h"']

// map of def-types into across-wasm types
const types = {
  i32: 'int32_t',
  u32: 'uint32_t',
  f32: 'float',
  u64: 'uint64_t',
  string: 'uint32_t',
  Vector: 'uint32_t',
  Rectangle: 'uint32_t',
  Dimensions: 'uint32_t',
  Image: 'uint32_t',
  Font: 'uint32_t',
  Sound: 'uint32_t',
  Tilemap: 'uint32_t',
  Color: 'uint32_t',
  TilemapProp: 'uint32_t',
  TilemapObject: 'uint32_t',
  TileLayerKind: 'int32_t',
  TilePropType: 'int32_t',
  ImageFilter: 'pntr_filter',
  Key: 'pntr_app_key',
  GamepadButton: 'pntr_app_gamepad_button',
  MouseButton: 'pntr_app_mouse_button',
  SfxParams: 'uint32_t',
  'Vector[]': 'uint32_t',
  'i32[]': 'uint32_t',
  SfxPresetType: 'SfxPresetType'
}

// map of cart function-names to host functions
// This also adds app/image for functions that need it
const functions = {
  current_time: 'null0_current_time(',
  delta_time: 'pntr_app_delta_time(null0_app',
  random_int: 'pntr_app_random(null0_app, ',
  random_seed_get: 'pntr_app_random_seed(null0_app',
  random_seed_set: 'pntr_app_random_set_seed(null0_app, ',
  load_sound: 'pntr_load_sound(null0_app, ',
  play_sound: 'pntr_play_sound(',
  stop_sound: 'pntr_stop_sound(',
  unload_sound: 'pntr_unload_sound(',
  key_pressed: 'pntr_app_key_pressed(null0_app, ',
  key_down: 'pntr_app_key_down(null0_app, ',
  key_released: 'pntr_app_key_released(null0_app, ',
  key_up: 'pntr_app_key_up(null0_app, ',
  gamepad_button_pressed: 'pntr_app_gamepad_button_pressed(null0_app, ',
  gamepad_button_down: 'pntr_app_gamepad_button_down(null0_app, ',
  gamepad_button_released: 'pntr_app_gamepad_button_released(null0_app, ',
  mouse_position: 'null0_mouse_position(',
  mouse_button_pressed: 'pntr_app_mouse_button_pressed(null0_app, ',
  mouse_button_down: 'pntr_app_mouse_button_down(null0_app, ',
  mouse_button_released: 'pntr_app_mouse_button_released(null0_app, ',
  mouse_button_up: 'pntr_app_mouse_button_up(null0_app, ',
  new_image: 'pntr_gen_image_color(',
  image_copy: 'pntr_image_copy(',
  image_subimage: 'pntr_image_subimage(',
  clear: 'pntr_clear_background(images[0], ',
  draw_point: 'pntr_draw_point(images[0], ',
  draw_line: 'pntr_draw_line(images[0], ',
  draw_rectangle: 'pntr_draw_rectangle_fill(images[0], ',
  draw_triangle: 'pntr_draw_triangle_fill(images[0], ',
  draw_ellipse: 'pntr_draw_ellipse_fill(images[0], ',
  draw_circle: 'pntr_draw_circle_fill(images[0], ',
  draw_polygon: 'pntr_draw_polygon_fill(images[0], ',
  draw_arc: 'pntr_draw_arc_fill(images[0], ',
  draw_rectangle_rounded: 'pntr_draw_rectangle_rounded_fill(images[0], ',
  draw_image: 'pntr_draw_image(images[0], ',
  draw_image_tint: 'pntr_draw_image_tint(images[0], ',
  draw_image_rotated: 'pntr_draw_image_rotated(images[0], ',
  draw_image_flipped: 'pntr_draw_image_flipped(images[0], ',
  draw_image_scaled: 'pntr_draw_image_scaled(images[0], ',
  draw_text: 'pntr_draw_text(images[0], ',
  save_image: 'pntr_save_image(',
  load_image: 'pntr_load_image(',
  image_resize: 'pntr_image_resize(',
  image_scale: 'pntr_image_scale(',
  image_color_replace: 'pntr_image_color_replace(',
  image_color_tint: 'pntr_image_color_tint(',
  image_color_fade: 'pntr_image_color_fade(',
  font_copy: 'pntr_font_copy(',
  font_scale: 'pntr_font_scale(',
  load_font_bmf: 'pntr_load_font_bmf(',
  load_font_bmf_from_image: 'pntr_load_font_bmf_from_image(',
  measure_text: 'pntr_measure_text_ex(',
  measure_image: 'null0_measure_image(',
  load_font_tty: 'pntr_load_font_tty(',
  load_font_tty_from_image: 'pntr_load_font_tty_from_image(',
  load_font_ttf: 'pntr_load_font_ttf(',
  image_color_invert: 'pntr_image_color_invert(',
  image_alpha_border: 'pntr_image_alpha_border(',
  image_crop: 'pntr_image_crop(',
  image_alpha_crop: 'pntr_image_alpha_crop(',
  image_color_brightness: 'pntr_image_color_brightness(',
  image_flip: 'pntr_image_flip(',
  image_color_contrast: 'pntr_image_color_contrast(',
  image_alpha_mask: 'pntr_image_alpha_mask(',
  image_rotate: 'pntr_image_rotate(',
  image_gradient: 'pntr_gen_image_gradient(',
  unload_image: 'pntr_unload_image(',
  unload_font: 'pntr_unload_font(',
  clear_image: 'pntr_clear_background(',
  draw_point_on_image: 'pntr_draw_point(',
  draw_line_on_image: 'pntr_draw_line(',
  draw_rectangle_on_image: 'pntr_draw_rectangle_fill(',
  draw_triangle_on_image: 'pntr_draw_triangle_fill(',
  draw_ellipse_on_image: 'pntr_draw_ellipse_fill(',
  draw_circle_on_image: 'pntr_draw_circle_fill(',
  draw_polygon_on_image: 'pntr_draw_polygon_fill(',
  draw_rectangle_rounded_on_image: 'pntr_draw_rectangle_rounded_fill(',
  draw_image_on_image: 'pntr_draw_image(',
  draw_image_tint_on_image: 'pntr_draw_image_tint(',
  draw_image_rotated_on_image: 'pntr_draw_image_rotated(',
  draw_image_flipped_on_image: 'pntr_draw_image_flipped(',
  draw_image_scaled_on_image: 'pntr_draw_image_scaled(',
  draw_text_on_image: 'pntr_draw_text(',
  draw_rectangle_outline: 'pntr_draw_rectangle_thick(images[0], ',
  draw_triangle_outline: 'pntr_draw_triangle_thick(images[0], ',
  draw_ellipse_outline: 'pntr_draw_ellipse_thick(images[0], ',
  draw_circle_outline: 'pntr_draw_circle_thick(images[0], ',
  draw_polygon_outline: 'pntr_draw_polygon_thick(images[0], ',
  draw_arc_outline: 'pntr_draw_arc_thick(images[0], ',
  draw_rectangle_rounded_outline: 'null0_draw_rectangle_thick_rounded(images[0], ',
  draw_rectangle_outline_on_image: 'pntr_draw_rectangle_thick(',
  draw_triangle_outline_on_image: 'pntr_draw_triangle_thick(',
  draw_ellipse_outline_on_image: 'pntr_draw_ellipse_thick(',
  draw_circle_outline_on_image: 'pntr_draw_circle_thick(',
  draw_polygon_outline_on_image: 'pntr_draw_polygon_thick(',
  draw_rectangle_rounded_outline_on_image: 'null0_draw_rectangle_thick_rounded(',
  file_read: 'fs_load_file(',
  file_write: 'fs_save_file(',
  file_append: 'fs_append_file(',
  get_write_dir: 'fs_get_write_dir(',
  color_tint: 'pntr_color_tint(',
  color_fade: 'pntr_color_fade(',
  color_brightness: 'pntr_color_brightness(',
  color_invert: 'pntr_color_invert(',
  color_alpha_blend: 'pntr_color_alpha_blend(',
  color_contrast: 'pntr_color_contrast(',
  color_bilinear_interpolate: 'pntr_color_bilinear_interpolate(',
  tts_sound: 'null0_tts_sound(',
  sfx_sound: 'null0_sfx_sound(',
  sfx_generate: 'null0_sfx_generate(',
  load_tilemap: 'null0_load_tiled(',
  unload_tilemap: 'pntr_unload_tiled(',
  tile_update: 'pntr_update_tiled(',
  tile_draw: 'pntr_draw_tiled(images[0], ',
  tile_draw_tint: 'pntr_draw_tiled(images[0], ',
  tile_draw_on_image: 'pntr_draw_tiled(',
  tile_draw_tile: 'null0_tile_draw_tile(images[0], ',
  tile_layer_count: 'null0_tile_layer_count(',
  tile_get_tile: 'null0_tile_get_tile(',
  tile_set_tile: 'null0_tile_set_tile(',
  tile_image: 'null0_tile_image(',
  tilemap_image: 'null0_gen_image_tiled(',
  tile_map_size: 'null0_tile_map_size(',
  tile_tile_size: 'null0_tile_tile_size(',
  tile_map_prop: 'null0_tile_map_prop(',
  tile_map_prop_count: 'null0_tile_map_prop_count(',
  tile_map_prop_at: 'null0_tile_map_prop_at(',
  tile_layer_index: 'null0_tile_layer_index(',
  tile_layer_name: 'null0_tile_layer_name(',
  tile_layer_type: 'null0_tile_layer_type(',
  tile_layer_size: 'null0_tile_layer_size(',
  tile_layer_visible: 'null0_tile_layer_visible(',
  tile_layer_prop: 'null0_tile_layer_prop(',
  tile_layer_prop_count: 'null0_tile_layer_prop_count(',
  tile_layer_prop_at: 'null0_tile_layer_prop_at(',
  tile_draw_layer: 'null0_tile_draw_layer(images[0], ',
  tile_draw_layer_tint: 'null0_tile_draw_layer(images[0], ',
  tile_draw_layer_on_image: 'null0_tile_draw_layer(',
  tile_layer_image: 'null0_tile_layer_image(',
  tile_gid_prop: 'null0_tile_gid_prop(',
  tile_gid_prop_count: 'null0_tile_gid_prop_count(',
  tile_gid_prop_at: 'null0_tile_gid_prop_at(',
  tile_object_count: 'null0_tile_object_count(',
  tile_object: 'null0_tile_object(',
  tile_object_index: 'null0_tile_object_index(',
  tile_object_prop: 'null0_tile_object_prop(',
  tile_object_prop_count: 'null0_tile_object_prop_count(',
  tile_object_prop_at: 'null0_tile_object_prop_at(',
  gui_begin_window: 'null0_gui_begin_window(',
  gui_end_window: 'mu_end_window(gui_ctx',
  gui_button: 'mu_button(gui_ctx, ',
  gui_label: 'mu_label(gui_ctx, ',
  gui_text: 'mu_text(gui_ctx, ',
  gui_checkbox: 'null0_gui_checkbox(',
  gui_slider: 'null0_gui_slider(',
  gui_layout_row: 'null0_gui_layout_row(',
  gui_end: 'null0_gui_end(',
  gui_draw: 'null0_gui_draw('
}

const cartStructName = (name) => `Null0Cart${name}`
const toCartName = (name) => `${name.charAt(0).toLowerCase() + name.slice(1)}_to_cart`

// map args to host-types
const argsMap = (args) =>
  Object.entries(args)
    .map(([name, type]) => `${types[type] || type} ${name}`)
    .join(', ')

// fixed trailing args pntr needs that the null0 API doesn't expose (e.g. tint)
const extraCallArgs = {
  draw_image_scaled: ', PNTR_WHITE',
  draw_image_scaled_on_image: ', PNTR_WHITE',
  tile_draw: ', PNTR_WHITE',
  tile_draw_on_image: ', PNTR_WHITE',
  tile_draw_tile: ', PNTR_WHITE',
  tile_draw_layer: ', PNTR_WHITE',
  tile_draw_layer_on_image: ', PNTR_WHITE'
}

// generate input/output mappers for args/return
function buildBody(name, args, returns) {
  const body = []
  const cleanup = []
  const callArgs = []
  const guards = []
  const allArgs = Object.entries(args)
  let i = 0
  for (const [name, type] of allArgs) {
    if (type === 'Color') {
      body.push(`pntr_color ${name}Host = copy_color_from_cart(${name});`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Rectangle') {
      body.push(`pntr_rectangle ${name}Host = copy_rectangle_from_cart(${name});`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Image') {
      body.push(`pntr_image* ${name}Host = get_image(${name});`)
      guards.push(`${name}Host`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Sound') {
      body.push(`pntr_sound* ${name}Host = get_sound(${name});`)
      guards.push(`${name}Host`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Font') {
      body.push(`pntr_font* ${name}Host = get_font(${name});`)
      guards.push(`${name}Host`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Tilemap') {
      body.push(`cute_tiled_map_t* ${name}Host = get_tilemap(${name});`)
      guards.push(`${name}Host`)
      callArgs.push(`${name}Host`)
    } else if (type === 'string') {
      body.push(`char* ${name}Host = copy_string_from_cart(${name});`)
      cleanup.push(`free(${name}Host);`)
      callArgs.push(`${name}Host`)
    } else if (type === 'bytes') {
      body.push(`unsigned char* ${name}Host = copy_memory_from_cart(${name}, ${allArgs[i + 1][0]});`)
      cleanup.push(`free(${name}Host);`)
      callArgs.push(`${name}Host`)
    } else if (type === 'Vector[]') {
      body.push(`pntr_vector* ${name}Host = copy_memory_from_cart(${name}, ${allArgs[i + 1][0]} * sizeof(pntr_vector));`)
      cleanup.push(`free(${name}Host);`)
      callArgs.push(`${name}Host`)
    } else if (type === 'i32[]') {
      body.push(`int32_t* ${name}Host = copy_memory_from_cart(${name}, ${allArgs[i + 1][0]} * sizeof(int32_t));`)
      cleanup.push(`free(${name}Host);`)
      callArgs.push(`${name}Host`)
    } else if (type === 'SfxParams') {
      body.push(`SfxParams* ${name}Host = copy_memory_from_cart(${name}, sizeof(SfxParams));`)
      cleanup.push(`free(${name}Host);`)
      callArgs.push(`${name}Host`)
    } else {
      callArgs.push(name)
    }
    i++
  }
  // bail out (with a warning from get_image/get_font/get_sound) on bad handles
  if (guards.length) {
    body.push(`if (${guards.map((g) => `${g} == NULL`).join(' || ')}) {`)
    body.push(indent([...cleanup, `return${returns && returns !== 'void' ? ' 0' : ''};`].join('\n')))
    body.push('}')
  }
  if (returns && returns !== 'void') {
    if (['i32', 'u32', 'f32'].includes(returns)) {
      body.push(`${types[returns]} retHost = ${functions[name]}${callArgs.join(', ')});`)
    } else {
      if (returns === 'string') {
        // host-side strings (interned by cute_tiled, string literals) get copied
        // into cart memory, and freed with everything else after this callback
        body.push(`uint32_t retHost = copy_string_to_cart(${functions[name]}${callArgs.join(', ')}));`)
      } else if (stringStructs[returns]) {
        body.push(`uint32_t retHost = ${toCartName(returns)}(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'Font') {
        body.push(`uint32_t retHost = add_font(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'Image') {
        body.push(`uint32_t retHost = add_image(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'SfxParams') {
        body.push(`SfxParams retHostVal = ${functions[name]}${callArgs.join(', ')});`)
        body.push(`uint32_t retHost = copy_memory_to_cart(&retHostVal, sizeof(SfxParams));`)
      } else if (returns === 'Sound') {
        body.push(`uint32_t retHost = add_sound(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'Tilemap') {
        body.push(`uint32_t retHost = add_tilemap(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'Color') {
        body.push(`uint32_t retHost = copy_color_to_cart(${functions[name]}${callArgs.join(', ')}));`)
      } else if (returns === 'Vector') {
        body.push(`pntr_vector retHostVal = ${functions[name]}${callArgs.join(', ')});`)
        body.push(`uint32_t retHost = copy_memory_to_cart(&retHostVal, sizeof(pntr_vector));`)
      } else if (returns === 'Rectangle') {
        body.push(`pntr_rectangle retHostVal = ${functions[name]}${callArgs.join(', ')});`)
        body.push(`uint32_t retHost = copy_memory_to_cart(&retHostVal, sizeof(pntr_rectangle));`)
      } else if (returns === 'Dimensions') {
        body.push(`pntr_vector retHostVal = ${functions[name]}${callArgs.join(', ')});`)
        body.push(`uint32_t retHost = copy_memory_to_cart(&retHostVal, sizeof(pntr_vector));`)
      } else {
        body.push(`${types[returns] || returns} retHost = ${functions[name]}${callArgs.join(', ')});`)
      }
    }
  } else {
    body.push(`${functions[name]}${callArgs.join(', ')}${extraCallArgs[name] || ''});`)
  }
  body.push(...cleanup)
  if (returns && returns !== 'void') {
    body.push(`return retHost;`)
  }
  return body.join('\n')
}

// TODO: I could build all of the above code with constants/enums/structs/scalars/callbacks

const { constants, enums, structs, scalars, callbacks, ...api } = await getApi()

// a struct whose members are all numbers goes to the cart as a straight memcpy.
// these ones carry strings, so they need a cart-layout mirror (every member 4
// bytes, strings as pointers into cart memory) and a converter that allocates
// each string there - the cart frees the lot when the callback returns
const cartMemberTypes = { i32: 'int32_t', u32: 'uint32_t', f32: 'float', u8: 'unsigned char', bool: 'int32_t', string: 'uint32_t' }
const cartMemberType = (type) => cartMemberTypes[type] || 'int32_t'
const stringStructs = Object.fromEntries(Object.entries(structs).filter(([, def]) => Object.values(def.members).includes('string')))

for (const [structName, structDef] of Object.entries(stringStructs)) {
  const members = Object.entries(structDef.members)
  out.push('', `// cart-layout ${structName}`)
  out.push('typedef struct {')
  for (const [member, type] of members) {
    out.push(`  ${cartMemberType(type)} ${member};`)
  }
  out.push(`} ${cartStructName(structName)};`, '')
  out.push(`// copy a ${structName} (and its strings) into cart memory`)
  out.push(`static uint32_t ${toCartName(structName)}(${structDef.host.replace('*', '')} v) {`)
  out.push(`  ${cartStructName(structName)} c;`)
  for (const [member, type] of members) {
    out.push(type === 'string' ? `  c.${member} = copy_string_to_cart(v.${member});` : `  c.${member} = (${cartMemberType(type)})v.${member};`)
  }
  out.push('  return copy_memory_to_cart(&c, sizeof(c));')
  out.push('}')
}

for (const [apiName, funcDef] of Object.entries(api)) {
  out.push('', `// ${apiName.toUpperCase()}`, '')
  for (const [funcName, { args, returns, description }] of Object.entries(funcDef)) {
    out.push(`// ${description}`)
    out.push(`HOST_FUNCTION(${types[returns] || returns}, ${funcName}, (${argsMap(args)}), {`)
    out.push(indent(buildBody(funcName, args, returns)))
    out.push('})', '')
  }
}

await writeFile('host/src/host.c', out.join('\n'))
