// Huella de todo el disco: dos jugadores con datos distintos (equipos, jugadores…) no pueden jugar entre sí aunque la ISO pese igual.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace pes6 {

// Vacío si no se pudo leer entero. No es criptográfica: detecta discos distintos, no a alguien que la falsifique.
inline std::string hashFile(const std::string &path) {
    const std::unique_ptr<std::FILE, int (*)(std::FILE *)> f(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!f) return "";
    std::vector<unsigned char> block(1u << 20);
    uint64_t h = 0xCBF29CE484222325ull, total = 0;
    for (size_t n; (n = std::fread(block.data(), 1, block.size(), f.get())) > 0; total += n) {
        std::memset(block.data() + n, 0, (8u - n % 8u) % 8u);
        for (size_t i = 0; i < n; i += 8) {
            uint64_t w;
            std::memcpy(&w, block.data() + i, 8);
            h = (h ^ w) * 0x9E3779B97F4A7C15ull;
            h ^= h >> 32;
        }
    }
    if (std::ferror(f.get()) || total == 0) return "";
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>((h ^ total) * 0x9E3779B97F4A7C15ull));
    return text;
}

// La huella guardada vale mientras el archivo no cambie de tamaño ni de fecha.
inline std::string discId(const std::string &path, const std::string &cache) {
    std::error_code a, b;
    const auto size = std::filesystem::file_size(path, a);
    const auto when = std::filesystem::last_write_time(path, b);
    if (a || b) return "";
    const std::string key = std::to_string(size) + " " + std::to_string(static_cast<long long>(when.time_since_epoch().count())) + " ";
    std::string line;
    std::getline(std::ifstream(cache), line);
    if (line.size() == key.size() + 16u && line.compare(0, key.size(), key) == 0) return line.substr(key.size());
    const std::string id = hashFile(path);
    if (!id.empty()) std::ofstream(cache) << key << id << "\n";
    return id;
}

// En segundo plano: son 1,6 GB la primera vez.
class DiscId {
public:
    void start(const std::string &path, const std::string &cache) {
        if (m_job) return;
        m_job = std::make_shared<Job>();
        std::thread([job = m_job, path, cache] { job->id = discId(path, cache); job->done = true; }).detach();
    }
    bool done() const { return m_job && m_job->done; }
    std::string id() const { return done() ? m_job->id : ""; }

private:
    struct Job { std::string id; std::atomic<bool> done{false}; };
    std::shared_ptr<Job> m_job;
};

}  // namespace pes6
