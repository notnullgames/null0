# Bureau (https://bureau.tubatuba.net) is React for game UIs. This builds its
# layout/text/painting and QuickJS into one main.wasm, and bakes in what turns a
# cart's TSX into QuickJS bytecode. See tools/docker/bureau-cart/

# every version is pinned: the bytecode is only good for the QuickJS that wrote
# it, and the glue in bureau-cart/ follows Bureau's (unversioned) bridge
FROM ghcr.io/webassembly/wasi-sdk:latest AS builder
ARG BUREAU_COMMIT=2bb2864d5cc9d12a8e5e10983f0c4fc7bbc2fd22
ARG QUICKJS_COMMIT=a317482bee503bd39541a86621a364645cc2d593
RUN apt-get update && \
  apt-get install -y --no-install-recommends git binaryen gcc libc6-dev fonttools && \
  rm -rf /var/lib/apt/lists/*

RUN fetch() { git init -q "$1" && git -C "$1" fetch -q --depth 1 "$2" "$3" && git -C "$1" checkout -q FETCH_HEAD && rm -rf "$1/.git"; } && \
  fetch /opt/bureau https://github.com/explodi/bureau.git ${BUREAU_COMMIT} && \
  fetch /opt/quickjs https://github.com/quickjs-ng/quickjs.git ${QUICKJS_COMMIT} && \
  rm -rf /opt/bureau/site /opt/bureau/examples

# the bytecode compiler (static, so it runs in the final image), and bureau's UI
# font cut down to latin: 5MB -> 36KB
RUN mkdir -p /opt/cart/fonts && cd /opt/quickjs && \
  gcc -O2 -w -static -D_GNU_SOURCE -DQUICKJS_NG_BUILD -o /usr/local/bin/qjsc qjsc.c quickjs.c quickjs-libc.c libregexp.c libunicode.c dtoa.c -lm -lpthread && \
  pyftsubset /opt/bureau/assets/fonts/Rathaus-Regular.ttf --output-file=/opt/cart/fonts/Rathaus-Regular.ttf \
    --unicodes='U+0020-007E,U+00A0-017F,U+2010-2026,U+20AC,U+2122,U+2190-2193,U+25A0-25FF,U+2713-2717' && \
  cp /opt/bureau/assets/fonts/Rathaus-OFL.txt /opt/cart/fonts/ && \
  cp -R /opt/bureau/assets/bureau /opt/cart/bureau && \
  rm -rf /opt/bureau/assets/fonts

COPY carts/c/null0.h /usr/local/include/
COPY tools/docker/quickjs-cart.c /opt/
COPY tools/docker/bureau-cart/ /opt/bureau-cart/
# in one step, so the build tree isn't kept
RUN cmake -G Ninja -S /opt/bureau-cart -B /tmp/build \
    -DCMAKE_TOOLCHAIN_FILE=/opt/wasi-sdk/share/cmake/wasi-sdk-p1.cmake \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DBUREAU_DIR=/opt/bureau \
    -DQUICKJS_DIR=/opt/quickjs \
    -DNULL0_BINDINGS=/opt/quickjs-cart.c \
    -DNULL0_INCLUDE=/usr/local/include && \
  (cd /tmp/build/_deps/bureau_freetype-src && git apply /opt/bureau-cart/freetype.patch) && \
  cmake --build /tmp/build --target cart && \
  mv /tmp/build/main.wasm /opt/cart/ && \
  rm -rf /tmp/build

FROM denoland/deno:debian-2.9.8
RUN apt-get update && apt-get install -y zip && rm -rf /var/lib/apt/lists/*

VOLUME /src
VOLUME /out
WORKDIR /src

COPY --from=builder /opt/bureau /opt/bureau
COPY --from=builder /usr/local/bin/qjsc /usr/local/bin/
# what goes in every cart: the runtime, and the UI font with its license
COPY --from=builder /opt/cart /usr/local/lib/bureau-cart

COPY tools/docker/zipcart.sh tools/docker/build_bureau.sh /usr/local/bin/
COPY tools/docker/bureau-cart/bundle.sh /usr/local/bin/
COPY carts/bureau/simple /tmp/warmup
RUN chmod +x /usr/local/bin/*.sh

# building a cart now downloads what the bundler needs, so that later builds work
# offline. they also run as any --user, and vite writes next to its config
ENV DENO_DIR=/opt/deno DENO_NO_UPDATE_CHECK=1
RUN cd /opt/bureau && deno install && \
  sed 's/ --cached-only//' /usr/local/bin/bundle.sh > /tmp/warmup.sh && mkdir /tmp/warm && \
  bash /tmp/warmup.sh /tmp/warmup /tmp/warm && \
  rm -rf /tmp/warm* && chmod -R a+rwX /opt/bureau /opt/deno

ENTRYPOINT ["build_bureau.sh"]
