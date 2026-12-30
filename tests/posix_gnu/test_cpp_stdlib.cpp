#include <algorithm>
#include <any>
#include <array>
#include <atomic>
#include <bitset>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cxxabi.h>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <latch>
#include <list>
#include <locale>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <random>
#include <ranges>
#include <regex>
#include <semaphore>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#if __has_include(<format>)
#include <format>
#endif
#if __has_include(<expected>)
#include <expected>
#endif

#ifndef CPP_STDLIB_IMPL
#if defined(_LIBCPP_VERSION)
#define CPP_STDLIB_IMPL "libc++"
#elif defined(__GLIBCXX__)
#define CPP_STDLIB_IMPL "libstdc++"
#else
#define CPP_STDLIB_IMPL "unknown"
#endif
#endif

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const char *name) {
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        std::printf("FAIL [%s]: %s\n", CPP_STDLIB_IMPL, name);
        std::fflush(stdout);
    }
}

namespace rtti_ns {
struct Base {
    virtual ~Base() = default;
    virtual int val() const { return 1; }
};
struct Derived : Base {
    int val() const override { return 42; }
};
struct Other : Base {
    int val() const override { return 99; }
};
} // namespace rtti_ns

struct CustomErr : std::runtime_error {
    int code;
    CustomErr(const char *m, int c) : std::runtime_error(m), code(c) {}
};

static void test_containers_algos() {
    std::vector<int> v{5, 3, 1, 4, 2};
    std::sort(v.begin(), v.end());
    check(v[0] == 1 && v[4] == 5, "vector+sort");
    int sum = std::accumulate(v.begin(), v.end(), 0);
    check(sum == 15, "accumulate");

    std::deque<int> dq{2, 3};
    dq.push_front(1);
    dq.push_back(4);
    check(dq.size() == 4 && dq.front() == 1 && dq.back() == 4, "deque");

    std::list<int> lst{3, 1, 2};
    lst.sort();
    check(lst.front() == 1 && lst.back() == 3, "list+sort");

    std::map<std::string, int> mp;
    mp["b"] = 2;
    mp["a"] = 1;
    check(mp.begin()->first == "a" && mp["b"] == 2, "map");

    std::unordered_map<std::string, int> ump{{"x", 10}, {"y", 20}};
    check(ump.at("x") + ump.at("y") == 30, "unordered_map");

    std::set<int> st{3, 1, 2, 2};
    check(st.size() == 3 && *st.begin() == 1, "set");

    std::unordered_set<int> ust{7, 8, 7, 9};
    check(ust.size() == 3 && ust.count(8) == 1, "unordered_set");

    std::array<int, 4> arr{1, 2, 3, 4};
    std::bitset<8> bs(0b10110010);
    check(arr[2] == 3 && bs.count() == 4, "array+bitset");

#if defined(__cpp_lib_ranges)
    auto even_sq = v
        | std::views::filter([](int x) { return x % 2 == 0; })
        | std::views::transform([](int x) { return x * x; });
    int rsum = 0;
    for (int x : even_sq) rsum += x;
    check(rsum == 20, "ranges filter+transform");
#endif
}

static void test_strings_charconv_format() {
    std::string s = "AmigaOS68k";
    std::string_view sv(s.data() + 5, 2);
    check(sv == "OS", "string_view");

    std::ostringstream oss;
    oss << "v=" << 2026 << ":" << sv;
    std::istringstream iss(oss.str());
    std::string got;
    iss >> got;
    check(got == "v=2026:OS", "sstream");

    char buf[64]{};
    auto r1 = std::to_chars(buf, buf + sizeof(buf), 123456);
    int parsed = 0;
    auto r2 = std::from_chars(buf, r1.ptr, parsed);
    check(r1.ec == std::errc{} && r2.ec == std::errc{} && parsed == 123456, "charconv int");

#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    double dval = 3.14159;
    auto d1 = std::to_chars(buf, buf + sizeof(buf), dval, std::chars_format::fixed, 5);
    double dp = 0.0;
    auto d2 = std::from_chars(buf, d1.ptr, dp);
    check(d1.ec == std::errc{} && d2.ec == std::errc{} && std::fabs(dp - dval) < 1e-4, "charconv double");
#endif

#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L
    std::string fmt = std::format("fmt={} hex={:#x}", 42, 0xAB);
    check(fmt == "fmt=42 hex=0xab", "std::format");
#endif
}

static void test_vocab_types() {
    std::optional<int> o;
    check(!o.has_value(), "optional empty");
    o = 77;
    check(o.value() == 77, "optional value");

    std::variant<int, std::string> var = std::string("hello");
    check(std::holds_alternative<std::string>(var) && std::get<std::string>(var) == "hello", "variant");

    std::any a = 321;
    check(std::any_cast<int>(a) == 321, "any");

    auto tup = std::make_tuple(1, std::string("two"), 3.0);
    check(std::get<0>(tup) == 1 && std::get<1>(tup) == "two", "tuple");

    int raw[3] = {10, 20, 30};
    std::span<int> sp(raw);
    check(sp.size() == 3 && sp[1] == 20, "span");

#if defined(__cpp_lib_expected) && __cpp_lib_expected >= 202202L
    std::expected<int, std::string> ex_ok = 99;
    std::expected<int, std::string> ex_err = std::unexpected(std::string("boom"));
    check(ex_ok.has_value() && ex_ok.value() == 99 && !ex_err.has_value() && ex_err.error() == "boom", "std::expected");
#endif
}

static void throw_nested() {
    try {
        throw CustomErr("inner", 7);
    } catch (...) {
        std::throw_with_nested(std::logic_error("outer"));
    }
}

static void test_exceptions_rtti() {
    bool caught = false;
    try {
        throw CustomErr("test_err", 123);
    } catch (const CustomErr &e) {
        caught = (e.code == 123 && std::string(e.what()) == "test_err");
    } catch (...) {
        caught = false;
    }
    check(caught, "derived exception catch");

    std::exception_ptr ep;
    try {
        throw std::runtime_error("eptr_msg");
    } catch (...) {
        ep = std::current_exception();
    }
    bool rethrown = false;
    try {
        if (ep) std::rethrow_exception(ep);
    } catch (const std::runtime_error &e) {
        rethrown = (std::string(e.what()) == "eptr_msg");
    }
    check(rethrown, "exception_ptr rethrow");

    bool nested_ok = false;
    try {
        throw_nested();
    } catch (const std::logic_error &e) {
        try {
            std::rethrow_if_nested(e);
        } catch (const CustomErr &inner) {
            nested_ok = (inner.code == 7 && std::string(e.what()) == "outer");
        }
    }
    check(nested_ok, "nested_exception");

    std::unique_ptr<rtti_ns::Base> b = std::make_unique<rtti_ns::Derived>();
    auto *d = dynamic_cast<rtti_ns::Derived *>(b.get());
    auto *o = dynamic_cast<rtti_ns::Other *>(b.get());
    check(d != nullptr && d->val() == 42 && o == nullptr, "dynamic_cast");

    int status = -1;
    char *dem = abi::__cxa_demangle(typeid(*b).name(), nullptr, nullptr, &status);
    bool dem_ok = (status == 0 && dem != nullptr && std::strstr(dem, "Derived") != nullptr);
    std::free(dem);
    check(dem_ok, "typeid + __cxa_demangle");
}

static void test_concurrency() {
    std::mutex mtx;
    std::condition_variable cv;
    bool ready = false;
    int shared = 0;

    std::thread t1([&]() {
        std::unique_lock<std::mutex> lk(mtx);
        cv.wait(lk, [&]() { return ready; });
        shared = 100;
    });
    {
        std::lock_guard<std::mutex> lk(mtx);
        ready = true;
    }
    cv.notify_one();
    t1.join();
    check(shared == 100, "thread+mutex+condvar");

    std::promise<int> prom;
    std::future<int> fut = prom.get_future();
    std::thread t2([&]() { prom.set_value(2025); });
    int fv = fut.get();
    t2.join();
    check(fv == 2025, "promise+future");

    std::atomic<int64_t> a64{0};
    std::thread t3([&]() {
        a64.store(0x123456789LL, std::memory_order_release);
        a64.notify_one();
    });
    a64.wait(0, std::memory_order_acquire);
    t3.join();
    check(a64.load() == 0x123456789LL, "atomic<int64_t>+wait/notify");

    std::latch lat(2);
    std::counting_semaphore<2> sem(0);
    std::atomic<int> lsum{0};
    std::thread t4([&]() {
        lsum.fetch_add(1);
        lat.count_down();
        sem.release();
    });
    lsum.fetch_add(2);
    lat.arrive_and_wait();
    sem.acquire();
    t4.join();
    check(lsum.load() == 3, "latch+counting_semaphore");
}

static void test_chrono_random_regex_locale() {
    auto s0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
    auto s1 = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(s1 - s0).count();
    auto sys = std::chrono::system_clock::now();
    auto hr = std::chrono::high_resolution_clock::now();
    check(ms >= 5 && sys.time_since_epoch().count() > 0 && hr.time_since_epoch().count() > 0, "chrono clocks+sleep_for");

    std::random_device rd;
    uint32_t seed = rd();
    std::mt19937_64 rng(seed ? seed : 0xCAFEBABEULL);
    uint64_t r_a = rng();
    uint64_t r_b = rng();
    check(r_a != r_b, "random_device+mt19937_64");

    std::regex re("([A-Za-z0-9]+)-([0-9]+)");
    std::smatch m;
    std::string txt = "CPU: m68k-68060 ok";
    bool rm = std::regex_match(std::string("amiga-32"), re);
    bool rs = std::regex_search(txt, m, re) && m[1] == "m68k" && m[2] == "68060";
    std::string rr = std::regex_replace(txt, re, "$1/$2");
    check(rm && rs && rr == "CPU: m68k/68060 ok", "regex match/search/replace");

    std::locale loc = std::locale::classic();
    const auto &ct = std::use_facet<std::ctype<char>>(loc);
    const auto &np = std::use_facet<std::numpunct<char>>(loc);
    check(ct.toupper('a') == 'A' && np.decimal_point() == '.', "locale classic facets");
}

static void test_filesystem() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path tmp = fs::temp_directory_path(ec);
    check(!ec && !tmp.empty(), "filesystem temp_directory_path");

    fs::path base = tmp / (std::string("cpp_fs_test_") + CPP_STDLIB_IMPL);
    fs::remove_all(base, ec);
    fs::path sub = base / "a" / "b";
    bool mk = fs::create_directories(sub, ec);
    check(mk && !ec && fs::is_directory(sub, ec), "filesystem create_directories");

    fs::path f1 = sub / "hello.txt";
    {
        std::ofstream ofs(f1);
        ofs << "Hello from " << CPP_STDLIB_IMPL << "\n";
    }
    auto fsz = fs::file_size(f1, ec);
    check(!ec && fsz > 10, "filesystem ofstream+file_size");

    std::string line;
    {
        std::ifstream ifs(f1);
        std::getline(ifs, line);
    }
    check(line.find("Hello from") == 0, "filesystem ifstream");

    int count = 0;
    for (const auto &ent : fs::directory_iterator(sub, ec)) {
        (void)ent;
        count++;
    }
    check(!ec && count == 1, "filesystem directory_iterator");

    fs::path f2 = sub / "renamed.txt";
    fs::rename(f1, f2, ec);
    check(!ec && !fs::exists(f1) && fs::exists(f2), "filesystem rename");

    auto sp = fs::space(tmp, ec);
    check(!ec && sp.capacity > 0, "filesystem space");

    fs::remove_all(base, ec);
    check(!ec && !fs::exists(base), "filesystem remove_all");
}

int main() {
    std::printf("[CPP-TEST:%s] starting (cplusplus=%ld)\n", CPP_STDLIB_IMPL, (long)__cplusplus);
    test_containers_algos();
    test_strings_charconv_format();
    test_vocab_types();
    test_exceptions_rtti();
    test_concurrency();
    test_chrono_random_regex_locale();
    test_filesystem();
    std::printf("[CPP-TEST:%s] SUMMARY: %d passed, %d failed\n", CPP_STDLIB_IMPL, g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
