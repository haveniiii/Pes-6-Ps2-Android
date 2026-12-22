import tests.helpers  # noqa: F401  (añade tools/ al path)
import medir_partido as mp

C = "[cuadros] dibujados/s={} saltados/s=0.0 tris_descartados/cuadro=1 lentos(>25ms)=1 peor={}ms\n"
P = "[perf] vsync=1 guest_vps=60.0 host_fps=1 audio_rate=1 audio_underruns=+0 x\n"


def test_background_stretch_is_flagged():
    ok = (C.format(30.0, 39) + P) * 10
    texto = C.format(5.0, 900) + "[pes6] escena 8/0/0\n" + ok + C.format(14.3, 272) * 8 + "[pes6] escena 4/0/0\n" + C.format(60.0, 17)
    (cuadros, perf), = mp.partidos(texto)
    assert (len(cuadros), len(perf)) == (18, 10)
    r = mp.resumen(cuadros, perf)
    assert "min 14.3" in r and "NO VALIDA" in r


def test_clean_match():
    (p,) = mp.partidos("[pes6] escena 8/0/0\n" + (C.format(30.0, 39) + P) * 10)
    assert "NO VALIDA" not in mp.resumen(*p) and "< 29,5: 0 de 9" in mp.resumen(*p)
