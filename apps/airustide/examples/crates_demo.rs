/// Demonstrates bundled offline crates on AmI x64.
fn main() {
    let hash = sha2::sha256("AmI x64");
    println!("SHA-256: {}", hash);
    println!("CRC-32:  {:08x}", crc32::hash("AmI x64"));
    println!("Adler32: {:08x}", flate2::adler32("AmI x64"));

    let json = serde_json::kv_str("os", "AmI x64");
    println!("JSON: {} valid={}", json, serde_json::is_valid(&json));

    let matched = regex::is_match("AmI.*64", "AmI x64 Rust");
    println!("Regex match: {}", matched);

    rand::seed(12345);
    println!("Rand 1..100: {}", rand::range(1, 100));
    println!("Time UTC: {}", chrono::now());
}

#[test]
fn test_crates() {
    assert_eq!(crc32::hash("hello"), 907060870);
    assert!(regex::is_match("^[0-9]+$", "68060"));
}
