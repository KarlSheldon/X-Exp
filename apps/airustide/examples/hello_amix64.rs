/// Hello World example for AmI x64 Rust 2021 on MC68060.
fn greet(target: &str) -> String {
    format!("Hello, {}! (AmI x64 Rust 1.78)", target)
}

fn main() {
    let msg = greet("Amiga 68060");
    println!("{}", msg);

    let mut sum: i64 = 0;
    for i in 1..=10 {
        sum += i;
    }
    println!("Sum 1..=10 = {} (hex: {:x})", sum, sum);
    println!("Sys: {}", amiga::sys_info());
}

#[test]
fn test_greet_and_sum() {
    let s = greet("RustIDE");
    assert!(s.contains("RustIDE"));
    assert_eq!(21 * 2, 42);
}
