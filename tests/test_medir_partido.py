import tests.helpers  # noqa: F401  (añade tools/ al path)
import medir_partido as mp

C = "[cuadros] dibujados/s={} saltados/s=0.0 tris_descartados/cuadro=1 lentos(>25ms)=1 peor={}ms\n"
P = "[perf] vsync=1 guest_vps=60.0 host_fps=1 audio_rate=1 audio_underruns=+0 x\n"
L = "[pes6] logica/s={} saltos=0 reloj=9000\n"


def test_background_stretch_is_flagged():
    ok = (C.format(30.0, 39) + P) * 10
    texto = C.format(5.0, 900) + "[pes6] escena 8/0/0\n" + ok + C.format(14.3, 272) * 8 + "[pes6] escena 4/0/0\n" + C.format(60.0, 17)
    (cuadros, perf, logica), = mp.partidos(texto)
    assert (len(cuadros), len(perf)) == (18, 10)
    r = mp.resumen(cuadros, perf, logica)
    assert "min 14.3" in r and "NO VALIDA" in r


def test_clean_match():
    (p,) = mp.partidos("[pes6] escena 8/0/0\n" + (C.format(60.0, 17) + P + L.format(60.0)) * 10)
    r = mp.resumen(*p)
    assert "NO VALIDA" not in r and "ventanas < 58: 0 de 9" in r and "lógica min 60.0" in r


def test_half_speed_match_is_not_hidden_by_a_steady_picture():
    (p,) = mp.partidos("[pes6] escena 8/0/0\n" + (C.format(30.0, 39) + P + L.format(30.0)) * 10)
    assert "lógica min 30.0 media 30.00 de 60; ventanas < 58: 9 de 9" in mp.resumen(*p)


def test_log_without_logic_steps_is_invalid():
    (p,) = mp.partidos("[pes6] escena 8/0/0\n" + (C.format(30.0, 39) + P) * 10)
    assert "NO VALIDA" in mp.resumen(*p)
