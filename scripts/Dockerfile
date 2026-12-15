FROM alpine:3.24
RUN apk add --no-cache build-base linux-headers libdatachannel-dev opus-dev libjpeg-turbo-dev gtk+3.0-dev libxkbcommon-dev curl-dev json-c-dev \
    font-dejavu ca-certificates alsa-utils foot wayland-dev libgcc-static libcap-dev libcap-static bubblewrap sdl2-dev \
    openssl-dev openssl-libs-static xz-dev xz-static bzip2-dev bzip2-static zlib-dev zlib-static \
    gstreamer-dev gst-plugins-base-dev libwebp-dev expat-dev libpng-dev
ARG WEBKIT=yes
RUN if [ "$WEBKIT" = yes ]; then apk add --no-cache webkit2gtk-4.1; fi
