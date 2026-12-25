#include "Allocators.hpp"
#include "List.hpp"
#include "Vector.hpp"
#include <chrono>
#include <iostream>
#include <fstream>
#include <list>
#include <string>
#include <vector>
#include <cstdint>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

std::size_t peak_kib() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return counters.PeakWorkingSetSize / 1024;
    return 0;
#else
#ifdef __linux__
    std::ifstream status("/proc/self/status");
    std::string key;
    while (status >> key) {
        if (key == "VmHWM:") {
            std::size_t kib = 0;
            status >> kib;
            return kib;
        }
        std::string rest;
        std::getline(status, rest);
    }
#endif
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
    return usage.ru_maxrss / 1024;
#else
    return usage.ru_maxrss;
#endif
#endif
}

template<class C, class A>
void benchmark(const std::string& container, const std::string& allocator,
               int count, int rounds) {
    std::uint64_t checksum = 0;
    auto start = std::chrono::steady_clock::now();
    {
        A alloc;
        for (int r = 0; r < rounds; ++r) {
            C c(alloc);
            for (int i = 0; i < count; ++i) c.push_back(i);
            for (int value : c) checksum += value;
            c.clear();
        }
    }
    auto end = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(end - start).count();
    std::cout << container << ',' << allocator << ',' << ms << ','
              << peak_kib() << ',' << checksum << '\n';
}

template<template<class> class A>
bool choose(const std::string& c, const std::string& a, int n, int rounds) {
    if (c == "List") benchmark<List<int, A<int>>, A<int>>(c, a, n, rounds);
    else if (c == "Vector") benchmark<Vector<int, A<int>>, A<int>>(c, a, n, rounds);
    else if (c == "std::list") benchmark<std::list<int, A<int>>, A<int>>(c, a, n, rounds);
    else if (c == "std::vector") benchmark<std::vector<int, A<int>>, A<int>>(c, a, n, rounds);
    else return false;
    return true;
}

int main(int argc, char** argv) {
    if (argc < 3 || argc > 5) {
        std::cout << "Usage: lab6_benchmark List|Vector|std::list|std::vector "
                     "std|arena|pool [count=100000] [rounds=5]\n";
        return argc == 1 ? 0 : 1;
    }
    try {
        std::string c = argv[1], a = argv[2];
        int n = argc > 3 ? std::stoi(argv[3]) : 100000;
        int rounds = argc > 4 ? std::stoi(argv[4]) : 5;
        if (n <= 0 || rounds <= 0) return 1;
        bool ok = false;
        if (a == "std") ok = choose<std::allocator>(c, a, n, rounds);
        else if (a == "arena") ok = choose<ArenaAllocator>(c, a, n, rounds);
        else if (a == "pool") ok = choose<PoolAllocator>(c, a, n, rounds);
        return ok ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
