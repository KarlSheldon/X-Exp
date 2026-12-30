/// Demonstrates ARexx IPC and System Clipboard from Rust.
fn main() {
    let ports = arexx::ports();
    println!("ARexx Ports: {}", ports);

    let clip_ok = amiga::clip_write("Copied from Rust 2021 on AmI x64!");
    println!("Clipboard write ok={}", clip_ok);

    let clip_txt = amiga::clip_read();
    println!("Clipboard read: {}", clip_txt);
}
