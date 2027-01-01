// Runs a Bureau UI (React, in TSX) as a null0 cart.
//
// Bureau's own host (src/js in its repo) runs Hermes on a thread of its own.
// A cart has neither threads nor C++ exceptions, so this drives Bureau's View
// from QuickJS on the cart's one thread, and paints its quads with
// draw_rectangle. The null0 API is there too, as plain globals, so the same cart
// can draw a game under its UI.

#include <quickjs.h>
#include <time.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "null0.hpp"
#include "view/view.h"

using bureau::KeyEvent;
using bureau::PointerEvent;
using Json = nlohmann::json;

#define NULL0_EXPORT(n) extern "C" __attribute__((export_name(n)))

// from the generated quickjs-cart.c
extern "C" {
extern JSRuntime *rt;
extern JSContext *ctx;
extern JSValue global;
void expose_things_to_js();
}

// Yoga throws when one of its asserts fails, and nothing here could catch it
extern "C" void *__cxa_allocate_exception(size_t) {
  __builtin_trap();
}
extern "C" void __cxa_throw(void *, void *, void (*)(void *)) {
  __builtin_trap();
}

static const int WIDTH = 640;
static const int HEIGHT = 480;

static bureau::View *view;

static double now() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000.0 + t.tv_nsec / 1000000.0;
}

// nothing when there is no such file
static std::shared_ptr<std::vector<uint8_t>> read_file(const std::string &path) {
  FILE *file = fopen((path.starts_with("/") ? path : "/" + path).c_str(), "rb");
  if (!file) {
    return nullptr;
  }
  auto bytes = std::make_shared<std::vector<uint8_t>>();
  uint8_t chunk[16384];
  size_t count;
  while ((count = fread(chunk, 1, sizeof(chunk), file)) > 0) {
    bytes->insert(bytes->end(), chunk, chunk + count);
  }
  fclose(file);
  return bytes;
}

// JS HELPERS

static void print_error(JSValueConst error) {
  const char *message = JS_ToCString(ctx, error);
  JSValue stack = JS_IsObject(error) ? JS_GetPropertyStr(ctx, error, "stack") : JS_UNDEFINED;
  const char *trace = JS_IsString(stack) ? JS_ToCString(ctx, stack) : nullptr;
  printf("%s\n%s", message ? message : "unknown error", trace ? trace : "");
  JS_FreeCString(ctx, message);
  JS_FreeCString(ctx, trace);
  JS_FreeValue(ctx, stack);
}

static void print_exception() {
  JSValue error = JS_GetException(ctx);
  print_error(error);
  JS_FreeValue(ctx, error);
}

static void run_jobs() {
  JSContext *context;
  int result;
  while ((result = JS_ExecutePendingJob(rt, &context)) != 0) {
    if (result < 0) {
      print_exception();
    }
  }
}

// calls fn, prints what it throws, and runs the promises it settled
static JSValue call(JSValueConst fn, int argc = 0, JSValue *argv = nullptr) {
  JSValue result = JS_Call(ctx, fn, JS_UNDEFINED, argc, argv);
  if (JS_IsException(result)) {
    print_exception();
    result = JS_UNDEFINED;
  }
  return result;
}

// call something main.tsx exports. false if it doesn't
static bool call_cart(const char *name, std::vector<JSValue> args = {}) {
  JSValue cart = JS_GetPropertyStr(ctx, global, "cart");
  JSValue fn = JS_IsObject(cart) ? JS_GetPropertyStr(ctx, cart, name) : JS_UNDEFINED;
  bool found = JS_IsFunction(ctx, fn);
  if (found) {
    JS_FreeValue(ctx, call(fn, args.size(), args.data()));
    run_jobs();
  }
  JS_FreeValue(ctx, fn);
  JS_FreeValue(ctx, cart);
  return found;
}

static JSValue to_js(const std::string &value) {
  return JS_NewStringLen(ctx, value.data(), value.size());
}

static JSValue to_js(const Json &value) {
  return to_js(value.dump(-1, ' ', false, Json::error_handler_t::replace));
}

template <typename T>
static JSValue list_to_js(const std::vector<T> &values) {
  JSValue array = JS_NewArray(ctx);
  for (size_t i = 0; i < values.size(); i++) {
    JS_SetPropertyUint32(ctx, array, i, JS_NewFloat64(ctx, values[i]));
  }
  return array;
}

static std::string string_from_js(JSValueConst value) {
  if (!JS_IsString(value)) {
    return {};
  }
  size_t length;
  const char *text = JS_ToCStringLen(ctx, &length, value);
  std::string out(text, length);
  JS_FreeCString(ctx, text);
  return out;
}

static double number_from_js(JSValueConst value) {
  double out = 0;
  if (JS_IsNumber(value)) {
    JS_ToFloat64(ctx, &out, value);
  }
  return out;
}

struct JsFunction {
  const char *name;
  int length; // QuickJS fills in missing args up to this, as undefined
  JSCFunction *call;
};

template <size_t N>
static void define(JSValue object, const JsFunction (&functions)[N]) {
  for (const JsFunction &f : functions) {
    JS_SetPropertyStr(ctx, object, f.name, JS_NewCFunction(ctx, f.call, f.name, f.length));
  }
}

#define ARGS JSContext *, JSValueConst, int, JSValueConst *args
#define NUM(i) number_from_js(args[i])
#define INT(i) ((int)number_from_js(args[i]))
#define STR(i) string_from_js(args[i])
#define BOOL(i) (JS_ToBool(ctx, args[i]) > 0)

// TIMERS

struct Timer {
  double at;
  double every; // 0 to run once
  JSValue fn;
};

static std::map<int, Timer> timers;
static std::map<int, JSValue> frames;
static int next_id = 1;

static JSValue add_timer(JSValueConst fn, double delay, bool repeat) {
  if (!JS_IsFunction(ctx, fn)) {
    return JS_NewInt32(ctx, 0);
  }
  delay = std::max(delay, repeat ? 1.0 : 0.0);
  timers[next_id] = Timer{now() + delay, repeat ? delay : 0, JS_DupValue(ctx, fn)};
  return JS_NewInt32(ctx, next_id++);
}

static void clear_timer(int id) {
  auto found = timers.find(id);
  if (found != timers.end()) {
    JS_FreeValue(ctx, found->second.fn);
    timers.erase(found);
  }
}

static void run_timers(double time) {
  std::vector<int> due;
  for (const auto &[id, timer] : timers) {
    if (timer.at <= time) {
      due.push_back(id);
    }
  }
  for (int id : due) {
    auto found = timers.find(id);
    // an earlier one may have cleared it
    if (found == timers.end()) {
      continue;
    }
    JSValue fn = JS_DupValue(ctx, found->second.fn);
    if (found->second.every > 0) {
      found->second.at = time + found->second.every;
    } else {
      clear_timer(id);
    }
    JS_FreeValue(ctx, call(fn));
    JS_FreeValue(ctx, fn);
    run_jobs();
  }
}

static void run_frames(double time) {
  // what these ask for is for the next frame
  std::map<int, JSValue> current;
  current.swap(frames);
  for (auto &[id, fn] : current) {
    JSValue stamp = JS_NewFloat64(ctx, time);
    JS_FreeValue(ctx, call(fn, 1, &stamp));
    JS_FreeValue(ctx, fn);
    run_jobs();
  }
}

static const JsFunction global_functions[] = {
  {"setTimeout", 2, [](ARGS) { return add_timer(args[0], NUM(1), false); }},
  {"setInterval", 2, [](ARGS) { return add_timer(args[0], NUM(1), true); }},
  {"setImmediate", 1, [](ARGS) { return add_timer(args[0], 0, false); }},
  {"clearTimeout", 1, [](ARGS) { clear_timer(INT(0)); return JS_UNDEFINED; }},
  {"clearInterval", 1, [](ARGS) { clear_timer(INT(0)); return JS_UNDEFINED; }},
  {"requestAnimationFrame", 1, [](ARGS) {
     frames[next_id] = JS_DupValue(ctx, args[0]);
     return JS_NewInt32(ctx, next_id++);
   }},
  {"cancelAnimationFrame", 1, [](ARGS) {
     auto found = frames.find(INT(0));
     if (found != frames.end()) {
       JS_FreeValue(ctx, found->second);
       frames.erase(found);
     }
     return JS_UNDEFINED;
   }},
  {"queueMicrotask", 1, [](ARGS) {
     JS_EnqueueJob(ctx, [](JSContext *context, int, JSValueConst *job) { return JS_Call(context, job[0], JS_UNDEFINED, 0, nullptr); }, 1, args);
     return JS_UNDEFINED;
   }}};

static const JsFunction performance_functions[] = {
  {"now", 0, [](ARGS) { return JS_NewFloat64(ctx, now()); }}};

// until Bureau's kit loads (if the cart uses it) and brings a better console
static JSValue print_args(JSContext *, JSValueConst, int argc, JSValueConst *argv) {
  for (int i = 0; i < argc; i++) {
    const char *text = JS_ToCString(ctx, argv[i]);
    printf("%s%s", i ? " " : "", text ? text : "");
    JS_FreeCString(ctx, text);
  }
  printf("\n");
  return JS_UNDEFINED;
}

static const JsFunction console_functions[] = {
  {"debug", 0, print_args},
  {"info", 0, print_args},
  {"log", 0, print_args},
  {"warn", 0, print_args},
  {"error", 0, print_args}};

// `__native`: what Bureau's TypeScript asks of its host. Same names and shapes as
// installViewBridge (src/js/view_bridge.cpp) and installServices (src/js/ui.cpp)

static JSValue commit(ARGS) {
  size_t offset, bytes, size;
  JSValue buffer = JS_GetTypedArrayBuffer(ctx, args[0], &offset, &bytes, nullptr);
  uint8_t *data = JS_IsException(buffer) ? nullptr : JS_GetArrayBuffer(ctx, &size, buffer);
  if (!data) {
    return JS_EXCEPTION;
  }
  int64_t count = 0;
  JS_GetLength(ctx, args[1], &count);
  std::vector<std::string> strings;
  strings.reserve(count);
  for (int64_t i = 0; i < count; i++) {
    JSValue value = JS_GetPropertyInt64(ctx, args[1], i);
    strings.push_back(string_from_js(value));
    JS_FreeValue(ctx, value);
  }
  bool ok = view->commit(reinterpret_cast<const int32_t *>(data + offset), bytes / sizeof(int32_t), strings);
  JS_FreeValue(ctx, buffer);
  return JS_NewBool(ctx, ok);
}

static const JsFunction native_functions[] = {
  {"commit", 2, commit},
  {"measure", 1, [](ARGS) {
     auto rect = view->measure(INT(0));
     return rect ? list_to_js<float>({rect->x, rect->y, rect->width, rect->height, view->scaleOf(INT(0))}) : JS_NULL;
   }},
  {"focusables", 2, [](ARGS) { return list_to_js(view->focusables(INT(0), BOOL(1))); }},
  {"navigable", 2, [](ARGS) { return list_to_js(view->navigable(STR(0), BOOL(1))); }},
  {"isNavigable", 1, [](ARGS) { return JS_NewBool(ctx, view->isNavigable(INT(0))); }},
  {"focus", 2, [](ARGS) { view->focus(INT(0), BOOL(1)); return JS_UNDEFINED; }},
  {"blur", 1, [](ARGS) { view->blur(INT(0)); return JS_UNDEFINED; }},
  {"contains", 2, [](ARGS) { return JS_NewBool(ctx, view->contains(INT(0), INT(1))); }},
  {"connected", 1, [](ARGS) { return JS_NewBool(ctx, view->connected(INT(0))); }},
  {"toolbar", 1, [](ARGS) { return JS_NewInt32(ctx, view->toolbar(INT(0))); }},
  {"scrollIntoView", 1, [](ARGS) { view->scrollIntoView(INT(0)); return JS_UNDEFINED; }},
  {"scrollBy", 3, [](ARGS) { view->scrollBy(INT(0), NUM(1), NUM(2)); return JS_UNDEFINED; }},
  {"horizontalScroller", 2, [](ARGS) { return JS_NewInt32(ctx, view->horizontalScroller(INT(0), INT(1))); }},
  {"control", 1, [](ARGS) { return to_js(view->control(INT(0))); }},
  {"press", 1, [](ARGS) { view->press(INT(0)); return JS_UNDEFINED; }},
  {"setControlValue", 2, [](ARGS) { view->setControlValue(INT(0), STR(1)); return JS_UNDEFINED; }},
  {"selectText", 1, [](ARGS) { view->selectText(INT(0)); return JS_UNDEFINED; }},
  {"measureText", 2, [](ARGS) { return JS_NewFloat64(ctx, view->measureText(STR(0), STR(1))); }},
  {"viewport", 0, [](ARGS) {
     auto rect = view->viewport();
     return list_to_js<float>({rect.x, rect.y, rect.width, rect.height});
   }},
  // no null0 screen folds
  {"division", 0, [](ARGS) { return JS_NULL; }},
  {"contentExtent", 1, [](ARGS) { return to_js(view->contentExtent(INT(0))); }},
  {"markNavigable", 3, [](ARGS) { view->markNavigable(INT(0), STR(1), BOOL(2)); return JS_UNDEFINED; }},
  {"find", 1, [](ARGS) { return JS_NewInt32(ctx, view->find(STR(0))); }},
  {"placeLayer", 3, [](ARGS) { view->placeLayer(INT(0), NUM(1), NUM(2)); return JS_UNDEFINED; }},
  {"setScale", 1, [](ARGS) { view->setUiScale(JS_IsNumber(args[0]) ? NUM(0) : 1); return JS_UNDEFINED; }},
  {"setInputMode", 1, [](ARGS) { view->setInputMode(STR(0)); return JS_UNDEFINED; }},
  {"setGamepadConnected", 1, [](ARGS) { view->setGamepadConnected(BOOL(0)); return JS_UNDEFINED; }},
  {"setCancelKey", 1, [](ARGS) { view->setCancelKey(STR(0)); return JS_UNDEFINED; }},
  {"setLanguage", 1, [](ARGS) { view->setLanguage(STR(0)); return JS_UNDEFINED; }},
  {"setSurface", 1, [](ARGS) { view->setSurface(INT(0)); return JS_UNDEFINED; }},
  {"pointer", 0, [](ARGS) { return list_to_js<float>({(float)view->pointerX(), (float)view->pointerY()}); }},
  {"safeArea", 0, [](ARGS) { return to_js(view->safeArea()); }},
  {"log", 2, [](ARGS) { printf("%s\n", STR(1).c_str()); return JS_UNDEFINED; }},
  {"randomBytes", 1, [](ARGS) {
     std::vector<uint8_t> bytes(std::clamp(INT(0), 0, 65536));
     arc4random_buf(bytes.data(), bytes.size());
     return list_to_js(bytes);
   }},
  {"language", 0, [](ARGS) { return JS_NewString(ctx, "en"); }},
  {"window", 0, [](ARGS) { return list_to_js<int>({WIDTH, HEIGHT, 1}); }},
  {"assetText", 2, [](ARGS) {
     auto bytes = read_file(STR(0));
     JSValue text = bytes ? JS_NewStringLen(ctx, (const char *)bytes->data(), bytes->size()) : JS_NULL;
     JS_FreeValue(ctx, call(args[1], 1, &text));
     JS_FreeValue(ctx, text);
     return JS_UNDEFINED;
   }}};

// the view calling into React: a node's handler, or (node 0) the kit's own
static Json dispatch(int node, std::string_view handler, const Json &event) {
  JSValue fn = JS_GetPropertyStr(ctx, global, "__nativeDispatch");
  if (!JS_IsFunction(ctx, fn)) {
    JS_FreeValue(ctx, fn);
    return nullptr;
  }
  JSValue args[] = {JS_NewInt32(ctx, node), JS_NewStringLen(ctx, handler.data(), handler.size()), to_js(event)};
  JSValue answer = call(fn, 3, args);
  for (JSValue arg : args) {
    JS_FreeValue(ctx, arg);
  }
  JS_FreeValue(ctx, fn);
  JSValue encoded = JS_JSONStringify(ctx, answer, JS_UNDEFINED, JS_UNDEFINED);
  JS_FreeValue(ctx, answer);
  Json out = nullptr;
  if (JS_IsString(encoded)) {
    out = Json::parse(string_from_js(encoded), nullptr, false);
  } else if (JS_IsException(encoded)) {
    print_exception();
  }
  JS_FreeValue(ctx, encoded);
  return out;
}

// promises that rejected and that nothing has caught yet
static std::vector<std::pair<void *, JSValue>> rejections;

static void track_rejection(JSContext *, JSValueConst promise, JSValueConst reason, bool handled, void *) {
  void *key = JS_VALUE_GET_PTR(promise);
  if (!handled) {
    rejections.emplace_back(key, JS_DupValue(ctx, reason));
    return;
  }
  for (auto it = rejections.begin(); it != rejections.end(); ++it) {
    if (it->first == key) {
      JS_FreeValue(ctx, it->second);
      rejections.erase(it);
      return;
    }
  }
}

static void report_rejections() {
  for (auto &[key, reason] : rejections) {
    printf("unhandled rejection: ");
    print_error(reason);
    JS_FreeValue(ctx, reason);
  }
  rejections.clear();
}

// PAINTING

struct Run {
  int x, y, width, height;
  Color color;
};

struct Page {
  int size = 0;
  std::vector<uint8_t> pixels; // premultiplied RGBA
};

static std::vector<Page> pages;
static std::vector<Run> runs;

static void upload_pages() {
  for (const auto &upload : view->takeUploads()) {
    if (upload.page >= (int)pages.size()) {
      pages.resize(upload.page + 1);
    }
    Page &page = pages[upload.page];
    if (page.size != upload.pageSize) {
      page.size = upload.pageSize;
      page.pixels.assign((size_t)page.size * page.size * 4, 0);
    }
    for (int y = 0; y < upload.height; y++) {
      memcpy(&page.pixels[((size_t)(upload.y + y) * page.size + upload.x) * 4], &upload.pixels[(size_t)y * upload.width * 4], (size_t)upload.width * 4);
    }
  }
}

static void paint_quad(std::vector<uint8_t> &canvas, const bureau::Quad &quad, const bureau::Clip &clip) {
  const float width = quad.x1 - quad.x0;
  const float height = quad.y1 - quad.y0;
  if (width <= 0 || height <= 0 || quad.a == 0) {
    return;
  }

  float left = quad.x0, top = quad.y0, right = quad.x1, bottom = quad.y1;
  const float cosine = std::cos(quad.angle);
  const float sine = std::sin(quad.angle);
  if (quad.angle != 0) {
    left = top = INFINITY;
    right = bottom = -INFINITY;
    for (float cx : {quad.x0, quad.x1}) {
      for (float cy : {quad.y0, quad.y1}) {
        const float x = quad.originX + (cx - quad.originX) * cosine - (cy - quad.originY) * sine;
        const float y = quad.originY + (cx - quad.originX) * sine + (cy - quad.originY) * cosine;
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
      }
    }
  }

  const int x0 = std::max({(int)std::lround(left), clip.x, 0});
  const int y0 = std::max({(int)std::lround(top), clip.y, 0});
  const int x1 = std::min({(int)std::lround(right), clip.x + clip.width, WIDTH});
  const int y1 = std::min({(int)std::lround(bottom), clip.y + clip.height, HEIGHT});

  const bool textured = quad.mode != bureau::QuadMode::Fill;
  if (textured && (quad.page >= pages.size() || pages[quad.page].size == 0)) {
    return;
  }

  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      if (quad.stipple && ((x / quad.stipple + y / quad.stipple) & 1)) {
        continue;
      }
      float px = x + 0.5f;
      float py = y + 0.5f;
      if (quad.angle != 0) {
        const float dx = px - quad.originX;
        const float dy = py - quad.originY;
        px = quad.originX + dx * cosine + dy * sine;
        py = quad.originY - dx * sine + dy * cosine;
        if (px < quad.x0 || px >= quad.x1 || py < quad.y0 || py >= quad.y1) {
          continue;
        }
      }

      // premultiplied, like the canvas
      unsigned r, g, b, a = quad.a;
      const uint8_t *texel = nullptr;
      if (textured) {
        const Page &page = pages[quad.page];
        const float u = quad.u0 + (quad.u1 - quad.u0) * (px - quad.x0) / width;
        const float v = quad.v0 + (quad.v1 - quad.v0) * (py - quad.y0) / height;
        const int tx = std::clamp((int)(u * page.size), 0, page.size - 1);
        const int ty = std::clamp((int)(v * page.size), 0, page.size - 1);
        texel = &page.pixels[((size_t)ty * page.size + tx) * 4];
        if (texel[3] == 0) {
          continue;
        }
      }
      if (quad.mode == bureau::QuadMode::Picture) {
        r = texel[0] * a / 255;
        g = texel[1] * a / 255;
        b = texel[2] * a / 255;
        a = texel[3] * a / 255;
      } else {
        if (texel) {
          a = a * texel[3] / 255;
        }
        r = quad.r * a / 255;
        g = quad.g * a / 255;
        b = quad.b * a / 255;
      }

      uint8_t *pixel = &canvas[((size_t)y * WIDTH + x) * 4];
      const unsigned keep = 255 - a;
      pixel[0] = r + pixel[0] * keep / 255;
      pixel[1] = g + pixel[1] * keep / 255;
      pixel[2] = b + pixel[2] * keep / 255;
      pixel[3] = a + pixel[3] * keep / 255;
    }
  }
}

// null0 can't take pixels from a cart, but a UI is mostly flat color: turn what
// Bureau painted into as few rectangles as is cheap to find
static void find_runs(const std::vector<uint8_t> &canvas) {
  runs.clear();
  std::vector<int> above(WIDTH, -1); // the run that starts in this column
  for (int y = 0; y < HEIGHT; y++) {
    const uint32_t *row = reinterpret_cast<const uint32_t *>(&canvas[(size_t)y * WIDTH * 4]);
    for (int x = 0; x < WIDTH;) {
      int end = x + 1;
      while (end < WIDTH && row[end] == row[x]) {
        end++;
      }
      Color color;
      memcpy(&color, &row[x], sizeof(color));
      if (color.a == 0) {
        x = end;
        continue;
      }
      // draw_rectangle wants straight alpha
      if (color.a != 255) {
        color.r = std::min(255, color.r * 255 / color.a);
        color.g = std::min(255, color.g * 255 / color.a);
        color.b = std::min(255, color.b * 255 / color.a);
      }
      Run *run = above[x] < 0 ? nullptr : &runs[above[x]];
      if (run && run->y + run->height == y && run->width == end - x && memcmp(&run->color, &color, sizeof(color)) == 0) {
        run->height++;
      } else {
        above[x] = runs.size();
        runs.push_back(Run{x, y, end - x, 1, color});
      }
      x = end;
    }
  }
}

static void paint() {
  static std::vector<uint8_t> canvas;
  upload_pages();
  canvas.assign((size_t)WIDTH * HEIGHT * 4, 0);
  const auto list = view->displayList();
  for (const auto &quad : list->quads) {
    paint_quad(canvas, quad, list->clips[std::min<size_t>(quad.clip, list->clips.size() - 1)]);
  }
  find_runs(canvas);
}

// INPUT

static float mouse_x = 0;
static float mouse_y = 0;
static bool shift = false;
static bool control = false;
static bool alt = false;
static bool meta = false;

static void send_pointer(PointerEvent::Kind kind, int button = 0) {
  PointerEvent event;
  event.kind = kind;
  event.x = mouse_x;
  event.y = mouse_y;
  event.button = button;
  event.shift = shift;
  event.control = control;
  event.alt = alt;
  event.meta = meta;
  view->pointer(event);
  run_jobs();
}

// what a browser would call it. letters and digits are their own ASCII
static KeyEvent key_event(int key) {
  static const std::map<int, std::pair<const char *, const char *>> named = {
    {KEY_SPACE, {" ", "Space"}},
    {KEY_ESCAPE, {"Escape", "Escape"}},
    {KEY_ENTER, {"Enter", "Enter"}},
    {KEY_TAB, {"Tab", "Tab"}},
    {KEY_BACKSPACE, {"Backspace", "Backspace"}},
    {KEY_INSERT, {"Insert", "Insert"}},
    {KEY_DELETE, {"Delete", "Delete"}},
    {KEY_RIGHT, {"ArrowRight", "ArrowRight"}},
    {KEY_LEFT, {"ArrowLeft", "ArrowLeft"}},
    {KEY_DOWN, {"ArrowDown", "ArrowDown"}},
    {KEY_UP, {"ArrowUp", "ArrowUp"}},
    {KEY_PAGE_UP, {"PageUp", "PageUp"}},
    {KEY_PAGE_DOWN, {"PageDown", "PageDown"}},
    {KEY_HOME, {"Home", "Home"}},
    {KEY_END, {"End", "End"}},
    {KEY_KP_DECIMAL, {".", "NumpadDecimal"}},
    {KEY_KP_DIVIDE, {"/", "NumpadDivide"}},
    {KEY_KP_MULTIPLY, {"*", "NumpadMultiply"}},
    {KEY_KP_SUBTRACT, {"-", "NumpadSubtract"}},
    {KEY_KP_ADD, {"+", "NumpadAdd"}},
    {KEY_KP_ENTER, {"Enter", "NumpadEnter"}},
    {KEY_KP_EQUAL, {"=", "NumpadEqual"}},
    {KEY_LEFT_SHIFT, {"Shift", "ShiftLeft"}},
    {KEY_LEFT_CONTROL, {"Control", "ControlLeft"}},
    {KEY_LEFT_ALT, {"Alt", "AltLeft"}},
    {KEY_LEFT_SUPER, {"Meta", "MetaLeft"}},
    {KEY_RIGHT_SHIFT, {"Shift", "ShiftRight"}},
    {KEY_RIGHT_CONTROL, {"Control", "ControlRight"}},
    {KEY_RIGHT_ALT, {"Alt", "AltRight"}},
    {KEY_RIGHT_SUPER, {"Meta", "MetaRight"}}};
  // hosts report keys, not text, so assume a US layout
  static const std::map<int, std::array<const char *, 3>> punctuation = {
    {KEY_APOSTROPHE, {"'", "\"", "Quote"}},
    {KEY_COMMA, {",", "<", "Comma"}},
    {KEY_MINUS, {"-", "_", "Minus"}},
    {KEY_PERIOD, {".", ">", "Period"}},
    {KEY_SLASH, {"/", "?", "Slash"}},
    {KEY_SEMICOLON, {";", ":", "Semicolon"}},
    {KEY_EQUAL, {"=", "+", "Equal"}},
    {KEY_LEFT_BRACKET, {"[", "{", "BracketLeft"}},
    {KEY_BACKSLASH, {"\\", "|", "Backslash"}},
    {KEY_RIGHT_BRACKET, {"]", "}", "BracketRight"}},
    {KEY_GRAVE_ACCENT, {"`", "~", "Backquote"}}};

  KeyEvent event;
  if (key >= KEY_A && key <= KEY_Z) {
    event.key = std::string(1, shift ? key : key - 'A' + 'a');
    event.code = std::string("Key") + (char)key;
  } else if (key >= KEY_0 && key <= KEY_9) {
    event.key = std::string(1, shift ? ")!@#$%^&*("[key - '0'] : key);
    event.code = std::string("Digit") + (char)key;
  } else if (key >= KEY_F1 && key <= KEY_F25) {
    event.key = event.code = "F" + std::to_string(key - KEY_F1 + 1);
  } else if (key >= KEY_KP_0 && key <= KEY_KP_9) {
    event.key = std::to_string(key - KEY_KP_0);
    event.code = "Numpad" + event.key;
  } else if (auto found = named.find(key); found != named.end()) {
    event.key = found->second.first;
    event.code = found->second.second;
  } else if (auto mark = punctuation.find(key); mark != punctuation.end()) {
    event.key = mark->second[shift ? 1 : 0];
    event.code = mark->second[2];
  }
  return event;
}

static void send_key(int key, bool down) {
  switch (key) {
  case KEY_LEFT_SHIFT:
  case KEY_RIGHT_SHIFT:
    shift = down;
    break;
  case KEY_LEFT_CONTROL:
  case KEY_RIGHT_CONTROL:
    control = down;
    break;
  case KEY_LEFT_ALT:
  case KEY_RIGHT_ALT:
    alt = down;
    break;
  case KEY_LEFT_SUPER:
  case KEY_RIGHT_SUPER:
    meta = down;
    break;
  }
  KeyEvent event = key_event(key);
  if (event.key.empty()) {
    return;
  }
  event.down = down;
  event.shift = shift;
  event.control = control;
  event.alt = alt;
  event.meta = meta;
  view->key(event);
  if (down && event.key.size() == 1 && !control && !alt && !meta) {
    view->typed(event.key);
  }
  run_jobs();
}

// null0's GamepadButton -> kit/input/pad_types.ts GamepadButton
static const std::map<int, int> PAD_BUTTONS = {
  {GAMEPAD_BUTTON_UP, 12},
  {GAMEPAD_BUTTON_RIGHT, 15},
  {GAMEPAD_BUTTON_DOWN, 13},
  {GAMEPAD_BUTTON_LEFT, 14},
  {GAMEPAD_BUTTON_Y, 3},
  {GAMEPAD_BUTTON_B, 1},
  {GAMEPAD_BUTTON_A, 0},
  {GAMEPAD_BUTTON_X, 2},
  {GAMEPAD_BUTTON_LEFT_SHOULDER, 4},
  {GAMEPAD_BUTTON_LEFT_TRIGGER, 6},
  {GAMEPAD_BUTTON_RIGHT_SHOULDER, 5},
  {GAMEPAD_BUTTON_RIGHT_TRIGGER, 7},
  {GAMEPAD_BUTTON_SELECT, 8},
  {GAMEPAD_BUTTON_START, 9},
  {GAMEPAD_BUTTON_LEFT_THUMB, 10},
  {GAMEPAD_BUTTON_RIGHT_THUMB, 11}};
static const int PAD_COUNT = 4;

struct Pad {
  bool seen = false;
  int buttons[16] = {};
};
static Pad pads[PAD_COUNT];

static void send_button(int button, unsigned int player, bool down) {
  // keys arrive here too, as player 9999, but the UI already has those as keys
  auto found = PAD_BUTTONS.find(button);
  if (player >= PAD_COUNT || found == PAD_BUTTONS.end()) {
    return;
  }
  int &held = pads[player].buttons[found->second];
  // some hosts repeat buttonDown every frame that it's held
  if (pads[player].seen && held == down) {
    return;
  }
  pads[player].seen = true;
  held = down;

  // what kit/native_platform.ts listens to, and useGamepad() reads
  Json snapshot = Json::array();
  for (int i = 0; i < PAD_COUNT; i++) {
    if (pads[i].seen) {
      snapshot.push_back({{"id", "null0-" + std::to_string(i)}, {"family", "generic"}, {"buttons", pads[i].buttons}, {"axes", {0, 0, 0, 0}}});
    }
  }
  JSValue fn = JS_GetPropertyStr(ctx, global, "__nativeGamepads");
  if (JS_IsFunction(ctx, fn)) {
    JSValue json = to_js(snapshot);
    JS_FreeValue(ctx, call(fn, 1, &json));
    JS_FreeValue(ctx, json);
  }
  JS_FreeValue(ctx, fn);
}

// CALLBACKS

NULL0_EXPORT("load")
void load() {
  rt = JS_NewRuntime();
  JS_SetMaxStackSize(rt, 4 * 1024 * 1024);
  JS_SetHostPromiseRejectionTracker(rt, track_rejection, nullptr);
  ctx = JS_NewContext(rt);
  global = JS_GetGlobalObject(ctx);
  expose_things_to_js();

  view = new bureau::View([](const std::string &path) { return read_file(path); });
  // each page is size * size * 4 bytes, twice
  view->setAtlas(1024, 4);
  auto tokens = read_file("/tokens.json");
  if (!tokens || !view->loadTokens(std::string_view((const char *)tokens->data(), tokens->size()))) {
    printf("could not load tokens.json\n");
  }
  view->setViewport(WIDTH, HEIGHT, 1);
  view->setLanguage("en");
  view->setDispatch(dispatch);

  define(global, global_functions);
  JSValue performance = JS_NewObject(ctx);
  define(performance, performance_functions);
  JS_SetPropertyStr(ctx, global, "performance", performance);
  JSValue console = JS_NewObject(ctx);
  define(console, console_functions);
  JS_SetPropertyStr(ctx, global, "console", console);
  JSValue native = JS_NewObject(ctx);
  define(native, native_functions);
  JS_SetPropertyStr(ctx, global, "__native", native);

  auto bytecode = read_file("/main.qbc");
  if (!bytecode) {
    printf("could not load main.qbc\n");
    return;
  }
  JSValue program = JS_ReadObject(ctx, bytecode->data(), bytecode->size(), JS_READ_OBJ_BYTECODE);
  // this also frees program
  JSValue result = JS_IsException(program) ? program : JS_EvalFunction(ctx, program);
  if (JS_IsException(result)) {
    print_exception();
  }
  JS_FreeValue(ctx, result);
  run_jobs();
  call_cart("load");
  fflush(stdout);
}

NULL0_EXPORT("update")
void update() {
  const double time = now();
  run_timers(time);
  run_frames(time);
  // the game draws first, and the UI goes over it
  if (!call_cart("update")) {
    clear(Color{0, 0, 0, 255});
  }
  if (view->frame(time)) {
    paint();
  }
  // laying out can call into React (onLayout, focus)
  run_jobs();
  for (const Run &run : runs) {
    draw_rectangle(run.x, run.y, run.width, run.height, run.color);
  }
  report_rejections();
  fflush(stdout);
}

NULL0_EXPORT("unload")
void unload() {
  call_cart("unload");
  fflush(stdout);
}

// what the UI does with each callback, before the cart gets it

static void ui_buttonDown(int button, unsigned int player) {
  send_button(button, player, true);
}

static void ui_buttonUp(int button, unsigned int player) {
  send_button(button, player, false);
}

static void ui_keyDown(int key) {
  send_key(key, true);
}

static void ui_keyUp(int key) {
  send_key(key, false);
}

// bureau: 0 left, 1 middle, 2 right
static int pointer_button(int button) {
  switch (button) {
  case MOUSE_BUTTON_RIGHT:
    return 2;
  case MOUSE_BUTTON_MIDDLE:
    return 1;
  default:
    return 0;
  }
}

static void ui_mouseDown(int button) {
  send_pointer(PointerEvent::Kind::Down, pointer_button(button));
}

static void ui_mouseUp(int button) {
  send_pointer(PointerEvent::Kind::Up, pointer_button(button));
}

static void ui_mouseMoved(float x, float y) {
  mouse_x = x;
  mouse_y = y;
  send_pointer(PointerEvent::Kind::Move);
}

#include "callbacks.hpp"
