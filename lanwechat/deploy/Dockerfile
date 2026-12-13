# syntax=docker/dockerfile:1
FROM rust:1.83-bookworm AS builder
WORKDIR /src
COPY Cargo.toml Cargo.lock ./
COPY crates ./crates
RUN cargo build --release --locked -p relay-server

FROM debian:bookworm-slim
RUN apt-get update \
    && apt-get install -y --no-install-recommends ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --home /data --shell /usr/sbin/nologin lanwechat \
    && mkdir -p /data && chown lanwechat:lanwechat /data
COPY --from=builder /src/target/release/relay-server /usr/local/bin/wechat-server
USER lanwechat
VOLUME ["/data"]
EXPOSE 8443
ENTRYPOINT ["wechat-server", "--bind", "0.0.0.0:8443", "--data-dir", "/data"]
