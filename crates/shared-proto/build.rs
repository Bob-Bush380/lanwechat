fn main() {
    let protoc_path = protoc_bin_vendored::protoc_bin_path()
        .expect("failed to locate vendored protoc binary");
    std::env::set_var("PROTOC", protoc_path);

    let mut config = prost_build::Config::new();
    config
        .compile_protos(&["proto/ipc.proto", "proto/relay.proto"], &["proto"])
        .expect("failed to compile protobuf schemas");

    println!("cargo:rerun-if-changed=proto/ipc.proto");
    println!("cargo:rerun-if-changed=proto/relay.proto");
}
