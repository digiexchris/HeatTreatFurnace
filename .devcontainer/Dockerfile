ARG DOCKER_TAG=v5.5.7
ARG NODE_TAG=22-bookworm-slim

FROM node:${NODE_TAG} AS node

FROM espressif/idf:${DOCKER_TAG}

ENV LC_ALL=C.UTF-8
ENV LANG=C.UTF-8

RUN apt-get update -y \
    && apt-get install -y --no-install-recommends \
        udev clang clang-tidy clangd libclang-rt-18-dev llvm libssl-dev zlib1g-dev unzip \
    && rm -rf /var/lib/apt/lists/*

COPY --from=node /usr/local/bin/node /usr/local/bin/node
COPY --from=node /usr/local/lib/node_modules /usr/local/lib/node_modules
RUN ln -s ../lib/node_modules/npm/bin/npm-cli.js /usr/local/bin/npm \
    && ln -s ../lib/node_modules/npm/bin/npx-cli.js /usr/local/bin/npx

# Must match firmware/lib/flatbuffers-* and the flatbuffers version in frontend/package.json
ARG FLATC_VERSION=23.5.26
ARG FLATC_SHA256=bc419762a9d545dec72cad81310bb88eb85c1114f0daaa4b46477de0bac361cd
RUN curl -fsSL -o /tmp/flatc.zip "https://github.com/google/flatbuffers/releases/download/v${FLATC_VERSION}/Linux.flatc.binary.clang%2B%2B-12.zip" \
    && echo "${FLATC_SHA256}  /tmp/flatc.zip" | sha256sum -c - \
    && unzip -q /tmp/flatc.zip -d /usr/local/bin \
    && rm /tmp/flatc.zip

# The CodeQL version must be one the coding standards release supports
ARG CODEQL_VERSION=2.23.9
ARG CODEQL_SHA256=15e935b4e96fb86141d435ec07d4fda8355e1e2152cf5a4b6d9080ae7290a9a5
ARG CODING_STANDARDS_VERSION=2.63.0
ARG CODING_STANDARDS_SHA256=897f8bfb5a13683ad611fcdd07e4cd2cd96ab3973253c439ea6fc8882b32c8cc
RUN curl -fsSL -o /tmp/codeql.zip "https://github.com/github/codeql-cli-binaries/releases/download/v${CODEQL_VERSION}/codeql-linux64.zip" \
    && echo "${CODEQL_SHA256}  /tmp/codeql.zip" | sha256sum -c - \
    && unzip -q /tmp/codeql.zip -d /opt \
    && rm /tmp/codeql.zip \
    && curl -fsSL -o /tmp/packs.zip "https://github.com/github/codeql-coding-standards/releases/download/v${CODING_STANDARDS_VERSION}/coding-standards-codeql-packs.zip" \
    && echo "${CODING_STANDARDS_SHA256}  /tmp/packs.zip" | sha256sum -c - \
    && mkdir -p /tmp/packs /opt/codeql-coding-standards/misra-cpp \
    && unzip -q /tmp/packs.zip -d /tmp/packs \
    && tar xzf /tmp/packs/misra-cpp-coding-standards.tgz -C /opt/codeql-coding-standards/misra-cpp \
    && rm -rf /tmp/packs /tmp/packs.zip
ENV PATH="/opt/codeql:${PATH}"

# Espressif's clang-tidy, which checks the ESP32 app
RUN python3 "$IDF_PATH/tools/idf_tools.py" install esp-clang \
    && rm -rf "$IDF_TOOLS_PATH/dist"

# Must match @playwright/test in frontend/package.json
ARG PLAYWRIGHT_VERSION=1.66.1
RUN npx -y playwright@${PLAYWRIGHT_VERSION} install --with-deps --only-shell chromium webkit \
    && rm -rf /var/lib/apt/lists/* ~/.npm

RUN echo "source /opt/esp/idf/export.sh > /dev/null 2>&1" >> ~/.bashrc

ENTRYPOINT [ "/opt/esp/entrypoint.sh" ]

CMD ["/bin/bash", "-c"]
