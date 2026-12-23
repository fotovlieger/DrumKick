FROM eclipse-temurin:17-jdk-jammy

ARG ANDROID_CMDLINE_TOOLS=17093898
ARG ANDROID_PLATFORM=35
ARG ANDROID_BUILD_TOOLS=35.0.0
ARG ANDROID_CMAKE=3.22.1
ARG ANDROID_NDK=28.1.13356709
ARG JUCE_VERSION=8.0.15

ENV DEBIAN_FRONTEND=noninteractive \
    ANDROID_HOME=/opt/android-sdk \
    ANDROID_SDK_ROOT=/opt/android-sdk \
    ANDROID_NDK_HOME=/opt/android-sdk/ndk/${ANDROID_NDK} \
    GRADLE_USER_HOME=/opt/gradle \
    JUCE_DIR=/opt/juce

ENV PATH="${ANDROID_HOME}/cmdline-tools/latest/bin:${ANDROID_HOME}/platform-tools:${PATH}"

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        clang-format \
        cmake \
        curl \
        file \
        gdb \
        git \
        libasound2-dev \
        libcurl4-openssl-dev \
        libfontconfig1-dev \
        libfreetype-dev \
        libgl1-mesa-dev \
        libjack-jackd2-dev \
        libusb-1.0-0 \
        libx11-dev \
        libx11-xcb-dev \
        libxcomposite-dev \
        libxcursor-dev \
        libxext-dev \
        libxinerama-dev \
        libxrandr-dev \
        libxrender-dev \
        ninja-build \
        openssh-client \
        openssh-server \
        pkg-config \
        rsync \
        strace \
        unzip \
        wget \
        xauth \
        x11-utils \
        xvfb \
        zip \
    && rm -rf /var/lib/apt/lists/*

RUN mkdir -p "${ANDROID_HOME}/cmdline-tools" \
    && curl -fsSL -o /tmp/cmdline-tools.zip \
       "https://dl.google.com/android/repository/commandlinetools-linux-${ANDROID_CMDLINE_TOOLS}_latest.zip" \
    && unzip -q /tmp/cmdline-tools.zip -d /tmp \
    && mv /tmp/cmdline-tools "${ANDROID_HOME}/cmdline-tools/latest" \
    && rm /tmp/cmdline-tools.zip

RUN yes | sdkmanager --sdk_root="${ANDROID_HOME}" --licenses > /dev/null 2>&1 || true

RUN sdkmanager --sdk_root="${ANDROID_HOME}" \
        "platform-tools" \
        "platforms;android-${ANDROID_PLATFORM}" \
        "build-tools;${ANDROID_BUILD_TOOLS}" \
        "cmake;${ANDROID_CMAKE}" \
        "ndk;${ANDROID_NDK}"

RUN git clone --depth 1 --branch "${JUCE_VERSION}" \
        https://github.com/juce-framework/JUCE.git "${JUCE_DIR}" \
    && rm -rf "${JUCE_DIR}/.git"

RUN mkdir -p /root/.android \
    && keytool -genkeypair -v \
        -keystore /root/.android/debug.keystore \
        -storetype JKS \
        -storepass android \
        -alias androiddebugkey \
        -keypass android \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Android Debug,O=Android,C=US"

RUN mkdir -p /src "${GRADLE_USER_HOME}" \
    && printf 'juce.dir=%s\n' "${JUCE_DIR}" > "${GRADLE_USER_HOME}/gradle.properties" \
    && mkdir -p /etc/ssh/sshd_config.d \
    && printf '%s\n' \
        'PermitRootLogin yes' \
        'PasswordAuthentication yes' \
        'PubkeyAuthentication yes' \
        'UsePAM no' \
        'X11Forwarding yes' \
        > /etc/ssh/sshd_config.d/10-drumkick.conf \
    && mkdir -p /run/sshd \
    && ssh-keygen -A

COPY docker-entrypoint.sh /usr/local/bin/docker-entrypoint.sh
RUN chmod +x /usr/local/bin/docker-entrypoint.sh

RUN printf '\ncd /src\n' >> /root/.bashrc

WORKDIR /src

EXPOSE 22

ENTRYPOINT ["/usr/local/bin/docker-entrypoint.sh"]
CMD ["sleep", "infinity"]
