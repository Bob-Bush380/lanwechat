//! Core daemon library surface.
//!
//! The binary in `main.rs` is a thin wrapper around these modules; exposing them
//! as a library lets integration tests drive a full client stack (registration,
//! X3DH, Double Ratchet, relay connection) without going through the Qt UI.

pub mod app_core;
pub mod attachments;
pub mod ipc_server;
pub mod local_db;
pub mod migration_backup;
pub mod net_client;
pub mod vault;
pub mod wire;
