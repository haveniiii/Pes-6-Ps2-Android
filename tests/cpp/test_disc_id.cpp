// La huella del disco: cambia con un solo byte aunque el tamaño sea el mismo, y se guarda.
#include <cstdlib>

#include "pes6_disc_id.h"

#define CHECK(c) do { if (!(c)) { std::printf("%s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace pes6;
namespace fs = std::filesystem;

int main() {
    const fs::path dir = fs::temp_directory_path() / ("pes6_disc_id_" + std::to_string(reinterpret_cast<uintptr_t>(&dir)));
    fs::create_directories(dir);
    const std::string iso = (dir / "a.iso").string(), cache = (dir / "id.txt").string();
    std::string data((3u << 20) + 5u, 'x');  // varios bloques y una cola que no es múltiplo de 8
    const auto put = [&] { std::ofstream(iso, std::ios::binary) << data; };
    put();
    const std::string first = hashFile(iso);
    CHECK(first.size() == 16u && first == hashFile(iso));
    for (const size_t at : {size_t(0), size_t(1u << 20), data.size() - 1u}) {
        data[at] ^= 1;
        put();
        CHECK(hashFile(iso) != first);
        data[at] ^= 1;
    }
    std::swap(data[0] = 'y', data[8]);  // los mismos bytes en otro orden
    put();
    CHECK(hashFile(iso) != first);

    const std::string id = discId(iso, cache);
    CHECK(id == hashFile(iso));
    std::string saved;
    std::getline(std::ifstream(cache), saved);
    std::ofstream(cache) << saved.substr(0, saved.size() - 16u) << "0123456789abcdef\n";
    CHECK(discId(iso, cache) == "0123456789abcdef");  // no la vuelve a calcular
    fs::last_write_time(iso, fs::last_write_time(iso) + std::chrono::seconds(5));
    CHECK(discId(iso, cache) == id);                  // el archivo cambió: sí
    std::ofstream(cache) << "basura\n";
    CHECK(discId(iso, cache) == id);
    CHECK(discId((dir / "no.iso").string(), cache).empty());

    DiscId d;
    CHECK(!d.done() && d.id().empty());
    d.start(iso, cache);
    while (!d.done()) std::this_thread::yield();
    CHECK(d.id() == id);
    fs::remove_all(dir);
    return 0;
}
