// Textos propios en dos idiomas: español si el teléfono está en español, inglés para los demás (docs/idioma.md).
#pragma once
#include <cstdlib>

namespace pes6 {

// PES6_LANG la pone Pes6Activity; sin ella (Mac, pruebas) va en español.
inline const char *tr(const char *es, const char *en) {
    const char *lang = std::getenv("PES6_LANG");
    return lang && lang[0] == 'e' && lang[1] == 'n' ? en : es;
}

}  // namespace pes6
