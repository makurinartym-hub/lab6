#include "Allocators.hpp"
#include "List.hpp"
#include "Vector.hpp"
#include <cstdint>
#include <iostream>
#include <list>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

struct alignas(128) Aligned { int value; };

void arena_alignment() {
    ArenaAllocator<std::byte> arena;
    for (int i = 0; i < 3000; ++i) {
        auto* p = arena.allocate(33, 128);
        CHECK(reinterpret_cast<std::uintptr_t>(p) % 128 == 0);
    }
    CHECK(arena.resource()->reserved_bytes() > 65536);
    auto* p = arena.allocate(100000, 256);
    CHECK(reinterpret_cast<std::uintptr_t>(p) % 256 == 0);
}

void arena_reset() {
    ArenaAllocator<int> a;
    auto* p = a.allocate(10);
    p[0] = 42;
    auto before = a.resource()->reserved_bytes();
    a.deallocate(p, 10);
    CHECK(a.resource()->reserved_bytes() == before);
    a.reset();
    CHECK(a.resource()->reserved_bytes() == 0);
    p = a.allocate(10);
    p[0] = 21;
    CHECK(p[0] == 21);
    a.deallocate(p, 10);
}

void pool_free_list() {
    PoolAllocator<Aligned> a;
    auto* p = a.allocate();
    auto* q = a.allocate();
    CHECK(p != q);
    CHECK(reinterpret_cast<std::uintptr_t>(p) % 128 == 0);
    a.deallocate(p);
    a.deallocate(q);
    CHECK(a.allocate() == q);
    CHECK(a.allocate() == p);
    a.deallocate(q);
    a.deallocate(p);
    auto* array = a.allocate(5);
    auto bytes = a.resource()->reserved_bytes();
    a.deallocate(array, 5);
    CHECK(a.allocate(5) == array);
    CHECK(a.resource()->reserved_bytes() == bytes);
    a.deallocate(array, 5);
}

template<template<class> class A>
void resource_lifetime() {
    using Alloc = A<int>;
    using Resource = typename std::remove_cvref_t<
        decltype(std::declval<Alloc>().resource())>::element_type;
    std::weak_ptr<Resource> weak;
    {
        Alloc a;
        weak = a.resource();
        auto* p = a.allocate(100);
        a.deallocate(p, 100);
        {
            A<double> rebound(a);
            CHECK(rebound == a);
        }
        CHECK(!weak.expired());
    }
    CHECK(weak.expired());
}

template<class C>
void container_test() {
    C c;
    for (int i = 0; i < 1000; ++i) c.push_back(i);
    CHECK(c.size() == 1000);
    int expected = 0;
    for (auto v : c) CHECK(v == expected++);
    C copy(c);
    CHECK(copy.size() == 1000 && copy.back() == 999);
    copy.pop_back();
    CHECK(c.size() == 1000 && copy.size() == 999);
    C moved(std::move(copy));
    CHECK(moved.size() == 999 && moved.back() == 998);
    C assigned;
    assigned.push_back(-1);
    assigned = c;
    CHECK(assigned.size() == 1000 && assigned.front() == 0);
    assigned = std::move(moved);
    CHECK(assigned.size() == 999);
    c.clear();
    CHECK(c.empty());
    c.push_back(30);
    CHECK(c.front() == 30);
}

template<template<class> class A>
void all_containers() {
    container_test<List<int, A<int>>>();
    container_test<Vector<int, A<int>>>();
    container_test<std::list<int, A<int>>>();
    container_test<std::vector<int, A<int>>>();
}

struct Tracked {
    static inline int alive = 0;
    Tracked() { ++alive; }
    Tracked(const Tracked&) { ++alive; }
    Tracked(Tracked&&) noexcept { ++alive; }
    ~Tracked() { --alive; }
};

void objects() {
    {
        List<Tracked, ArenaAllocator<Tracked>> list;
        list.push_back(Tracked{});
        CHECK(Tracked::alive == 1);
        list.clear();
        CHECK(Tracked::alive == 0);
        std::list<Tracked, PoolAllocator<Tracked>> pool;
        pool.emplace_back();
        CHECK(Tracked::alive == 1);
    }
    CHECK(Tracked::alive == 0);
}

int main() {
    int passed = 0;
    auto run = [&](const char* name, auto test) {
        try {
            test();
            ++passed;
            std::cout << "[PASS] " << name << '\n';
        } catch (const std::exception& e) {
            std::cerr << "[FAIL] " << name << ": " << e.what() << '\n';
        }
    };
    run("Arena alignment and large chunks", arena_alignment);
    run("Arena reset", arena_reset);
    run("Pool free list and arrays", pool_free_list);
    run("Arena resource lifetime", resource_lifetime<ArenaAllocator>);
    run("Pool resource lifetime", resource_lifetime<PoolAllocator>);
    run("Standard allocator / four containers", all_containers<std::allocator>);
    run("Arena allocator / four containers", all_containers<ArenaAllocator>);
    run("Pool allocator / four containers", all_containers<PoolAllocator>);
    run("Object destructors", objects);
    std::cout << passed << "/9 tests passed\n";
    return passed == 9 ? 0 : 1;
}
