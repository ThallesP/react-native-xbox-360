set -e
cd "$(dirname "$0")/../.."
Q=native/vendor/quickjs
V=$(cat $Q/VERSION)
mkdir -p build/host
/usr/lib/llvm-18/bin/clang -O1 -g -w -fsanitize=address,undefined -fno-omit-frame-pointer -D_GNU_SOURCE -DCONFIG_VERSION="\"$V\"" \
  -Inative/gpu -Inative/ui -Inative/text -Inative/vendor/yoga -Inative/vendor/stb -Inative/js -I$Q \
  $Q/quickjs.c $Q/libregexp.c $Q/libunicode.c $Q/cutils.c $Q/dtoa.c native/js/js-runtime.c native/js/js-prelude.S \
  native/vendor/yoga/Yoga.c native/vendor/yoga/YGEnums.c native/vendor/yoga/YGNodeList.c \
  native/text/text.c native/text/text-atlas.c native/text/text-font.c native/text/stb-truetype.c \
  native/ui/view.c native/ui/layout.c native/ui/render.c native/ui/shapes.c native/ui/events.c native/ui/images.c \
  native/ui/focus.c native/ui/ui.c native/ui/keyboard-host.c native/ui/ui-binding.c native/ui/ui-commands.c native/ui/ui-lock-host.c native/gpu/gpu-host.c tests/host/app-host.c \
  -lm -lpthread -o build/host/app-host-asan
