#!/usr/bin/env python3
"""
analizar.py - Analiza mediciones.csv y genera graficos/ y analisis.pdf.

Uso:
  python analizar.py --csv mediciones.csv --dispositivo "Pixel 6 API 34 (emulador arm64)" \
                     --nucleos 4 --simd-real si --salida .

Los tiempos, speedups y comparaciones del PDF se calculan a partir del CSV. Los GB/s
son una estimacion (13 bytes por pixel) y las explicaciones de causas son hipotesis.
Requiere: pip install pandas numpy matplotlib reportlab
"""
import argparse, os
import numpy as np, pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import getSampleStyleSheet, ParagraphStyle
from reportlab.lib.units import cm
from reportlab.platypus import SimpleDocTemplate, Paragraph, Spacer, Table, TableStyle, Image, PageBreak

ap = argparse.ArgumentParser()
ap.add_argument("--csv", default="mediciones.csv")
ap.add_argument("--salida", default=".")
ap.add_argument("--dispositivo", default="No especificado")
ap.add_argument("--nucleos", type=int, default=0, help="nucleos del dispositivo donde se midio")
ap.add_argument("--simd-real", default="si", choices=["si", "no"],
                help="si = NEON real (arm64); no = NEON traducido a SSE (x86_64)")
args = ap.parse_args()

graf = os.path.join(args.salida, "graficos"); os.makedirs(graf, exist_ok=True)
df = pd.read_csv(args.csv)
df["config"] = df.apply(lambda r: r.implementacion if r.hilos <= 1 else f"{r.implementacion}-{r.hilos}h-{r.modo_hilos}", axis=1)
RES = list(dict.fromkeys(df.resolucion))
ALG = ["binario", "gradual"]

# ---------- Estadisticas por configuracion ----------
g = df.groupby(["resolucion", "algoritmo", "implementacion", "hilos", "modo_hilos"])["tiempo_ms"]
est = g.agg(promedio="mean", mediana="median", desv="std", mejor="min", n="count").reset_index()
base = est[est.implementacion == "secuencial"].set_index(["resolucion", "algoritmo"])
est["speedup"] = est.apply(lambda r: base.loc[(r.resolucion, r.algoritmo), "mediana"] / r.mediana, axis=1)
est["cv_pct"] = 100 * est.desv / est.promedio
est["mpix_s"] = est.apply(lambda r: (df[df.resolucion == r.resolucion].pixeles.iloc[0] / 1e6) / (r.mediana / 1000), axis=1)
est["gb_s"] = est.mpix_s * 13 / 1000   # 8 B leidos (I y F) + 4 B (O) + 1 B (mascara) por pixel
est.to_csv(os.path.join(args.salida, "estadisticas.csv"), index=False, float_format="%.5f")
n_rep = int(est.n.iloc[0])

# Control de la base: el secuencial deberia rendir parecido (Mpix/s) en todas las resoluciones.
# Si una se aleja mas de 25% de la mediana, sus speedups no son fiables.
dudosas = []
for alg in ALG:
    s = est[(est.algoritmo == alg) & (est.implementacion == "secuencial")]
    ref = s.mpix_s.median()
    for r in s.itertuples():
        if abs(r.mpix_s / ref - 1) > 0.25:
            dudosas.append(f"{r.resolucion} {alg} ({r.mpix_s:.0f} Mpix/s; mediana entre resoluciones: {ref:.0f})")
if dudosas:
    print("AVISO: base secuencial inconsistente, conviene repetir el benchmark:", "; ".join(dudosas))

def fila(res, alg, impl, hilos=1, modo="-"):
    s = est[(est.resolucion == res) & (est.algoritmo == alg) & (est.implementacion == impl) &
            (est.hilos == hilos) & (est.modo_hilos == modo)]
    return s.iloc[0]

def mejor_mt(res, alg, impl):
    s = est[(est.resolucion == res) & (est.algoritmo == alg) & (est.implementacion == impl)]
    return s.loc[s.speedup.idxmax()]

# ---------- Graficos ----------
plt.rcParams.update({"font.size": 9})
# 1) Tiempo por implementacion (mejor config de MT/hibrida), por resolucion
for alg in ALG:
    fig, ax = plt.subplots(figsize=(6.4, 3.6))
    ancho = 0.2
    x = np.arange(len(RES))
    for k, (impl, et) in enumerate([("secuencial", "Secuencial"), ("simd", "SIMD"),
                                    ("multithreading", "Multithreading (mejor)"), ("hibrida", "Hibrida (mejor)")]):
        vals = [fila(r, alg, impl)["mediana"] if impl in ("secuencial", "simd") else mejor_mt(r, alg, impl)["mediana"] for r in RES]
        ax.bar(x + (k - 1.5) * ancho, vals, ancho, label=et)
    ax.set_xticks(x); ax.set_xticklabels(RES); ax.set_yscale("log")
    ax.set_ylabel("Mediana del tiempo del algoritmo (ms, escala log)"); ax.set_title(f"Tiempo por implementacion - {alg}")
    ax.legend(); ax.grid(axis="y", alpha=.3); fig.tight_layout()
    fig.savefig(os.path.join(graf, f"tiempo_{alg}.png"), dpi=150); plt.close(fig)

# 2) Speedup vs resolucion
fig, axs = plt.subplots(1, 2, figsize=(7.2, 3.4), sharey=True)
for ax, alg in zip(axs, ALG):
    for impl, et in [("simd", "SIMD"), ("multithreading", "MT (mejor)"), ("hibrida", "Hibrida (mejor)")]:
        v = [fila(r, alg, impl)["speedup"] if impl == "simd" else mejor_mt(r, alg, impl)["speedup"] for r in RES]
        ax.plot(RES, v, marker="o", label=et)
    ax.axhline(1, color="gray", ls="--", lw=.8); ax.set_title(alg); ax.grid(alpha=.3)
    ax.set_xlabel("Resolucion")
axs[0].set_ylabel("Speedup vs secuencial (mediana)"); axs[0].legend()
fig.tight_layout(); fig.savefig(os.path.join(graf, "speedup_resolucion.png"), dpi=150); plt.close(fig)

# 3) Speedup vs hilos (pool) para cada resolucion
fig, axs = plt.subplots(1, 2, figsize=(7.2, 3.4), sharey=True)
for ax, impl in zip(axs, ["multithreading", "hibrida"]):
    for r in RES:
        s = est[(est.resolucion == r) & (est.algoritmo == "gradual") & (est.implementacion == impl) & (est.modo_hilos == "pool")].sort_values("hilos")
        ax.plot(s.hilos, s.speedup, marker="o", label=r)
    ax.axhline(1, color="gray", ls="--", lw=.8); ax.set_title(f"{impl} (pool, gradual)"); ax.set_xlabel("Hilos"); ax.grid(alpha=.3)
axs[0].set_ylabel("Speedup vs secuencial"); axs[0].legend(fontsize=7)
fig.tight_layout(); fig.savefig(os.path.join(graf, "speedup_hilos.png"), dpi=150); plt.close(fig)

# 4) Costo de crear hilos: pool vs crear cada cuadro (hibrida gradual, max hilos)
hmax = int(est.hilos.max())
fig, ax = plt.subplots(figsize=(6.4, 3.4))
x = np.arange(len(RES))
vp = [fila(r, "gradual", "hibrida", hmax, "pool")["mediana"] for r in RES]
vs = [fila(r, "gradual", "hibrida", hmax, "crear_cada_cuadro")["mediana"] for r in RES]
ax.bar(x - .2, vp, .4, label="Pool persistente"); ax.bar(x + .2, vs, .4, label="Crear hilos cada cuadro")
ax.set_xticks(x); ax.set_xticklabels(RES); ax.set_ylabel("Mediana (ms)"); ax.set_yscale("log")
ax.set_title(f"Costo de crear hilos (hibrida, gradual, {hmax} hilos)"); ax.legend(); ax.grid(axis="y", alpha=.3)
fig.tight_layout(); fig.savefig(os.path.join(graf, "costo_hilos.png"), dpi=150); plt.close(fig)

# 5) Dispersion de repeticiones (caja) para 1280x720 gradual
fig, ax = plt.subplots(figsize=(6.4, 3.4))
res_caja = "1280x720" if "1280x720" in RES else RES[-1]
cfgs = [("secuencial", 1, "-"), ("simd", 1, "-"), ("multithreading", hmax, "pool"), ("hibrida", hmax, "pool")]
datos, etq = [], []
for impl, h, m in cfgs:
    d = df[(df.resolucion == res_caja) & (df.algoritmo == "gradual") & (df.implementacion == impl) & (df.hilos == h) & (df.modo_hilos == m)]
    datos.append(d.tiempo_ms.values); etq.append(f"{impl}\n{h}h" if h > 1 else impl)
ax.boxplot(datos, tick_labels=etq); ax.set_yscale("log"); ax.set_ylabel(f"ms por cuadro ({n_rep} repeticiones)")
ax.set_title(f"Variabilidad entre repeticiones - {res_caja}, gradual"); ax.grid(axis="y", alpha=.3)
fig.tight_layout(); fig.savefig(os.path.join(graf, "variabilidad.png"), dpi=150); plt.close(fig)

# ---------- Texto del analisis (cifras calculadas) ----------
st = getSampleStyleSheet()
H1 = ParagraphStyle("H1", parent=st["Heading1"], fontSize=15)
H2 = ParagraphStyle("H2", parent=st["Heading2"], fontSize=12)
P = ParagraphStyle("P", parent=st["BodyText"], fontSize=9.5, leading=13, spaceAfter=5)
SM = ParagraphStyle("SM", parent=P, fontSize=8, leading=10)

def tabla(rows, widths=None, fs=7.5):
    t = Table(rows, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#DDE6F0")),
                           ("FONTSIZE", (0, 0), (-1, -1), fs), ("GRID", (0, 0), (-1, -1), .3, colors.grey),
                           ("ALIGN", (1, 0), (-1, -1), "CENTER")]))
    return t

R = []
R += [Paragraph("Laboratorio 12 - Evaluacion de rendimiento del Chroma Key", H1),
      Paragraph("IEE06 Arquitectura de Computadoras - Chroma Key en tiempo real con SIMD (ARM NEON) y multithreading", P)]
nuc = f"{args.nucleos} nucleos" if args.nucleos else "numero de nucleos no indicado"
simd_txt = ("intrinsecos NEON ejecutados en hardware ARM" if args.simd_real == "si" else
            "los intrinsecos NEON se traducen a instrucciones SSE con NEON_2_SSE.h (el equipo es x86_64), por lo que el SIMD medido es SSE y no NEON real")
R += [Paragraph("1. Condiciones de la medicion", H2),
      Paragraph(f"Dispositivo: <b>{args.dispositivo}</b> ({nuc}). Aqui {simd_txt}. "
                f"Tras un calentamiento inicial se hicieron {n_rep} rondas; en cada ronda todas las configuraciones se miden una vez, "
                "cada una precedida por una ejecucion de calentamiento que no se cuenta. "
                "Se mide solo el tiempo del algoritmo (funcion procesar); la adquisicion y la visualizacion se miden aparte en la aplicacion. "
                "Como los tiempos tienen picos por el sistema operativo, se usa la <b>mediana</b> para calcular el speedup y se reportan tambien promedio, desviacion estandar y mejor tiempo. "
                "Speedup = mediana secuencial / mediana de la implementacion. La version secuencial se compilo con la vectorizacion automatica desactivada.", P)]

for alg in ALG:
    R += [Paragraph(f"2. Resultados - Chroma Key {alg}", H2)]
    rows = [["Resolucion", "Implementacion", "Promedio ms", "Mediana ms", "Desv. ms", "Mejor ms", "Speedup", "Mpix/s"]]
    for r in RES:
        sel = [fila(r, alg, "secuencial"), fila(r, alg, "simd"), mejor_mt(r, alg, "multithreading"), mejor_mt(r, alg, "hibrida")]
        for s in sel:
            nom = s.implementacion + (f" ({int(s.hilos)}h {s.modo_hilos})" if s.hilos > 1 else "")
            rows.append([r, nom, f"{s.promedio:.3f}", f"{s.mediana:.3f}", f"{s.desv:.3f}", f"{s.mejor:.3f}", f"{s.speedup:.2f}", f"{s.mpix_s:.0f}"])
    R += [tabla(rows, [2.1*cm, 4.3*cm, 2.1*cm, 2.1*cm, 1.8*cm, 1.8*cm, 1.6*cm, 1.6*cm]), Spacer(1, 6)]
    R += [Image(os.path.join(graf, f"tiempo_{alg}.png"), 12.5*cm, 7*cm)]
R += [PageBreak(), Paragraph("3. Speedup, hilos y costo de crearlos", H2),
      Image(os.path.join(graf, "speedup_resolucion.png"), 15*cm, 7.1*cm),
      Image(os.path.join(graf, "speedup_hilos.png"), 15*cm, 7.1*cm), PageBreak(),
      Image(os.path.join(graf, "costo_hilos.png"), 12.5*cm, 6.6*cm),
      Image(os.path.join(graf, "variabilidad.png"), 12.5*cm, 6.6*cm)]

# ---- Discusion basada en cifras ----
rg = RES[-1]; rp = RES[0]
simd_g = fila(rg, "gradual", "simd"); simd_b = fila(rg, "binario", "simd")
mt_g = mejor_mt(rg, "gradual", "multithreading"); hy_g = mejor_mt(rg, "gradual", "hibrida")
mt_p = mejor_mt(rp, "gradual", "multithreading"); hy_p = mejor_mt(rp, "gradual", "hibrida")
sp_p = fila(rp, "gradual", "hibrida", hmax, "pool"); ss_p = fila(rp, "gradual", "hibrida", hmax, "crear_cada_cuadro")
sp_g = fila(rg, "gradual", "hibrida", hmax, "pool"); ss_g = fila(rg, "gradual", "hibrida", hmax, "crear_cada_cuadro")
seq_g = fila(rg, "gradual", "secuencial")
mejor_global = est[(est.resolucion == rg) & (est.algoritmo == "gradual")].sort_values("mediana").iloc[0]
mejor_bin = est[(est.resolucion == rg) & (est.algoritmo == "binario")].sort_values("mediana").iloc[0]
cv_max = est.cv_pct.max()

# Multithreading: speedup segun el numero de hilos (pool) y conclusion segun las cifras
def por_hilos(impl):
    s = est[(est.resolucion == rg) & (est.algoritmo == "gradual") & (est.implementacion == impl) &
            (est.modo_hilos == "pool")].sort_values("hilos")
    return ", ".join(f"{int(r.hilos)} hilos: {r.speedup:.2f}" for r in s.itertuples())

if mt_g.speedup > 1.15:
    concl_mt = f"Sin SIMD hay ganancia por paralelismo en {rg}"
    concl_mt += ", mayor que en la resolucion mas pequena. " if mt_g.speedup > 1.1 * mt_p.speedup else ". "
else:
    concl_mt = (f"Sin SIMD casi no hay ganancia en {rg}. El CSV no permite saber la causa; son posibles la falta de "
                "nucleos libres, el costo de sincronizar o un limite de memoria. ")

# Pool contra crear hilos: se comparan TODAS las combinaciones, no solo un caso
cmp_h = est[est.hilos > 1].pivot_table(index=["resolucion", "algoritmo", "implementacion", "hilos"],
                                       columns="modo_hilos", values="mediana")
razon = cmp_h["crear_cada_cuadro"] / cmp_h["pool"]
gana_pool = int((razon > 1.05).sum()); gana_crear = int((razon < 0.95).sum())
similar = len(razon) - gana_pool - gana_crear
concl_pool = ("En estas mediciones el pool resulta mejor con mas frecuencia, y es el que usa la app por defecto."
              if gana_pool > gana_crear else
              "En estas mediciones el pool no muestra una ventaja general sobre crear los hilos en cada cuadro.")

# Cuello de botella: si el binario mueve bastantes mas datos, la memoria no frena al gradual
rel_mem = mejor_bin.gb_s / mejor_global.gb_s
if rel_mem > 1.2:
    concl_mem = ("Como el mismo equipo mueve bastantes mas datos por segundo en binario, la memoria no es lo que frena "
                 "al gradual: su limite parece estar en el calculo (conversion a float y mezcla por canal).")
elif rel_mem >= 0.8:
    concl_mem = ("Las dos cifras son parecidas aunque el gradual calcula mas, lo que es compatible con un limite de "
                 "memoria o cache; para confirmarlo habria que medir el ancho de banda del equipo.")
else:
    concl_mem = "El binario resulta mas lento que el gradual, algo inesperado: conviene repetir las mediciones."

R += [Paragraph("4. Analisis", H2)]
if dudosas:
    R += [Paragraph("<b>Atencion.</b> La version secuencial rinde de forma muy distinta segun la resolucion en: "
                    + "; ".join(dudosas) + ". Los speedups de esos casos no son fiables; conviene repetir el benchmark.", P)]
R += [Paragraph(f"<b>SIMD.</b> En {rg} (gradual) la version SIMD tarda {simd_g.mediana:.2f} ms contra {seq_g.mediana:.2f} ms de la secuencial: speedup {simd_g.speedup:.2f}. "
                f"En binario el speedup SIMD es {simd_b.speedup:.2f}. Cada instruccion procesa 16 pixeles, pero el speedup no llega a 16 porque hay que desentrelazar (vld4q), ensanchar a 16 y 32 bits para no desbordar al sumar los cuadrados, y volver a entrelazar al guardar. "
                "El caso gradual hace mas trabajo por pixel (conversion a float y mezcla en 16 bits), por eso su aceleracion es distinta a la del binario.", P),
      Paragraph(f"<b>Multithreading.</b> En {rg} el mejor multithreading (sin SIMD) fue con {int(mt_g.hilos)} hilos ({mt_g.modo_hilos}) con speedup {mt_g.speedup:.2f}, y el hibrido con {int(hy_g.hilos)} hilos ({hy_g.modo_hilos}) llego a {hy_g.speedup:.2f}. "
                f"En {rp} el mejor multithreading dio {mt_p.speedup:.2f} y el hibrido {hy_p.speedup:.2f}. "
                + concl_mt +
                f"Speedup en {rg} con pool, multithreading: {por_hilos('multithreading')}; hibrida: {por_hilos('hibrida')}.", P),
      Paragraph(f"<b>Costo de crear hilos.</b> De {len(razon)} combinaciones (resolucion, algoritmo, implementacion, hilos), comparando medianas, el pool fue mas de 5% mas rapido en {gana_pool}, crear los hilos en cada cuadro en {gana_crear} y en {similar} la diferencia no paso de 5%. "
                f"La razon crear/pool va de {razon.min():.2f} a {razon.max():.2f}. "
                f"Ejemplo, hibrida gradual con {hmax} hilos: {ss_p.mediana:.3f} ms creando contra {sp_p.mediana:.3f} ms con pool en {rp}, y {ss_g.mediana:.3f} ms contra {sp_g.mediana:.3f} ms en {rg}. "
                "Crear un hilo requiere llamadas al sistema operativo (reservar pila, registrarlo en el planificador), un costo que no depende del tamano de la imagen y pesa mas cuanto menos dura el algoritmo. "
                + concl_pool, P),
      Paragraph(f"<b>Cuello de botella.</b> En {rg} la mejor configuracion gradual proceso {mejor_global.mpix_s:.0f} Mpix/s (unos {mejor_global.gb_s:.1f} GB/s) y la mejor binaria {mejor_bin.mpix_s:.0f} Mpix/s (unos {mejor_bin.gb_s:.1f} GB/s), estimando 13 bytes por pixel (8 leidos, 5 escritos). "
                + concl_mem +
                " Ademas, en la aplicacion completa el tiempo del algoritmo es solo una parte: tambien cuentan la copia y giro del cuadro de la camara (adquisicion), el llenado de los bitmaps (visualizacion) y el dibujo de la UI. "
                "La app muestra esos tiempos por separado (Algoritmo / Adquisicion / Visualizacion / Total / FPS). Los FPS reales los limita la camara (normalmente 30 FPS) aunque el algoritmo sea mas rapido.", P),
      Paragraph(f"<b>Variabilidad.</b> El coeficiente de variacion (desviacion/promedio) llega hasta {cv_max:.0f}% en alguna configuracion, y puede deberse al planificador del sistema, a otros procesos o a cambios de frecuencia del CPU entre repeticiones. "
                f"Por eso se usan {n_rep} repeticiones y la mediana, que es menos sensible a esos picos que el promedio.", P),
      Paragraph("<b>Equivalencia de resultados.</b> Se comprueba aparte, no con este CSV: tests/test_equivalencia.cpp exige que las cuatro implementaciones den imagenes identicas bit a bit (con tamanos no multiplos de 16, distintos colores y umbrales) y que la diferencia con la formula en doble precision no pase de 1 nivel de 255.", P),
      Paragraph("5. Limitaciones", H2),
      Paragraph("Las mediciones usan una escena sintetica reproducible (no la camara) para que las implementaciones se comparen con la misma entrada. "
                "Los resultados dependen del dispositivo, y en un emulador tambien del equipo anfitrion; no se pueden extrapolar a un celular real.", P)]

SimpleDocTemplate(os.path.join(args.salida, "analisis.pdf"), pagesize=A4, leftMargin=2*cm, rightMargin=2*cm,
                  topMargin=1.8*cm, bottomMargin=1.8*cm, title="Lab 12 - Evaluacion de rendimiento").build(R)
print("OK: analisis.pdf, estadisticas.csv y graficos/ generados")
