/// AmI x64 MC68060 System, Graphics & Sound Showcase (Rust 2021).
fn main() {
    println!("=== AmI x64 Rust 68060 SDK ===");
    println!("CPU  : {}", amiga_sys::cpu_info());
    println!("MEM  : {}", amiga_sys::mem_summary());
    println!("TASKS: {}", amiga_sys::task_count());
    println!("NET  : {}", amiga_sys::net_info());
    println!("USB  : {}", amiga_sys::usb_count());
    println!("PRN  : {}", amiga_sys::printer_status());
    println!("DL   : {}", amiga_sys::downloads_dir());
    println!("GPU  : {}", amiga_gfx::gpu_info());

    amiga_sys::clip_write("Hello from Rust 68060!");
    println!("CLIP : {}", amiga_sys::clip_read());

    let win = amiga_gfx::win_open("Rust 68060 Gfx", 320, 180);
    let bg = amiga_gfx::rgb(16, 28, 64);
    let fg = amiga_gfx::rgb(255, 210, 80);
    let accent = amiga_gfx::rgb(214, 52, 42);
    amiga_gfx::win_clear(win, bg);
    amiga_gfx::win_rect(win, 4, 4, 312, 172, fg);
    amiga_gfx::win_fill_circle(win, 250, 90, 36, accent);
    amiga_gfx::win_text(win, 16, 24, "AmI x64 Rust 68060", fg);
    amiga_gfx::win_present(win);
    amiga_gfx::win_close(win);

    let scr = amiga_gfx::scr_open("RustScreen", 320, 200, 32);
    let spr = amiga_gfx::spr_alloc(16, 16, 32, scr);
    amiga_gfx::spr_fill_circle(spr, accent);
    amiga_gfx::spr_move(spr, 100, 80);
    amiga_gfx::spr_show(spr, 1);
    let bob = amiga_gfx::bob_create(scr, 24, 24, 1);
    amiga_gfx::bob_fill_rect(bob, fg);
    amiga_gfx::bob_update(bob, 60, 60, 1, 1);
    amiga_gfx::bob_destroy(bob);
    amiga_gfx::spr_free(spr);
    amiga_gfx::scr_close(scr);

    println!("MIDI : {}", amiga_sound::midi_online());
    println!("RATE : {}", amiga_sound::sample_rate());
    amiga_sound::play_boing(120);
    amiga_sound::play_beep(880.0, 60);
    amiga_sound::play_chord(261.63, 329.63, 392.0, 80, 40);
    amiga_sound::midi_note(60, 100, 0);
}

#[test]
fn test_amiga_68060_crates() {
    assert_eq!(amiga_gfx::rgb(255, 128, 0), 0xFFFF8000);
    assert_eq!(amiga_sound::sample_rate(), 22050);
    assert!(amiga_sys::mem_free() > 0);
    assert!(amiga_sound::midi_online());
}
