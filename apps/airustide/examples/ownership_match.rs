/// Demonstrates structs, enums, impl methods, match, and ownership.
struct Point {
    x: i64,
    y: i64,
}

impl Point {
    fn new(x: i64, y: i64) -> Point {
        Point { x: x, y: y }
    }

    fn dist_sq(self) -> i64 {
        self.x * self.x + self.y * self.y
    }
}

enum Status {
    Idle,
    Running(i64),
    Done,
}

fn describe(s: Status) -> i64 {
    match s {
        Status::Idle => 0,
        Status::Running(n) => n,
        Status::Done => 100,
    }
}

fn main() {
    let p = Point::new(3, 4);
    println!("Point dist^2 = {}", p.dist_sq());

    let st = Status::Running(42);
    println!("Status value = {}", describe(st));

    let v = vec![10, 20, 30, 40];
    println!("Vec sum = {} len = {}", v.sum(), v.len());
}

#[test]
fn test_point() {
    let p = Point::new(3, 4);
    assert_eq!(p.dist_sq(), 25);
}
