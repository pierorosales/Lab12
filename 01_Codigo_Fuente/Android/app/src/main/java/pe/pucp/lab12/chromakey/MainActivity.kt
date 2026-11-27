package pe.pucp.lab12.chromakey

import android.Manifest
import android.annotation.SuppressLint
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.ImageDecoder
import android.graphics.Matrix
import android.os.Build
import android.os.Bundle
import android.util.Size
import android.view.MotionEvent
import android.view.View
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.ImageView
import android.widget.RadioGroup
import android.widget.SeekBar
import android.widget.Spinner
import android.widget.TextView
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.appcompat.widget.SwitchCompat
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.resolutionselector.AspectRatioStrategy
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.core.content.ContextCompat
import java.nio.ByteBuffer
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.concurrent.thread

class MainActivity : AppCompatActivity() {

    // ---- Vistas ----
    private lateinit var imgO: ImageView
    private lateinit var imgM: ImageView
    private lateinit var imgP: ImageView
    private lateinit var txtStats: TextView
    private lateinit var txtColor: TextView
    private lateinit var viewColor: View
    private lateinit var txtT1: TextView
    private lateinit var txtT2: TextView

    // ---- Parametros (se leen desde el hilo de analisis, por eso @Volatile) ----
    @Volatile private var algoritmo = 1            // 0 binario, 1 gradual
    @Volatile private var t1 = 80
    @Volatile private var t2 = 120
    @Volatile private var simd = true
    @Volatile private var multihilo = true
    @Volatile private var hilos = 4
    @Volatile private var crearCadaCuadro = false
    @Volatile private var vista = 3                // 0 original, 1 mascara, 2 procesada, 3 las tres
    @Volatile private var refR = 20
    @Volatile private var refG = 200
    @Volatile private var refB = 35
    @Volatile private var midiendo = false         // true durante el benchmark (pausa el analisis)

    private val resoluciones = listOf(Size(320, 240), Size(640, 480), Size(1280, 720), Size(1920, 1080))
    private var resolucionActual = resoluciones[1]

    // ---- Camara y bitmaps ----
    private val ejecutorAnalisis = Executors.newSingleThreadExecutor()
    private var proveedor: ProcessCameraProvider? = null
    private var bmpO: Bitmap? = null
    private var bmpM: Bitmap? = null
    private var bmpP: Bitmap? = null
    private val guardarPedido = AtomicBoolean(false)

    // ---- Medicion de tiempos ----
    private var ultimoCuadroNs = 0L
    private var fps = 0.0
    private var ultimaActualizacionUi = 0L

    private val pedirCamara = registerForActivityResult(ActivityResultContracts.RequestPermission()) { ok ->
        if (ok) iniciarCamara() else Toast.makeText(this, "Se necesita permiso de camara", Toast.LENGTH_LONG).show()
    }

    private val elegirFondo = registerForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri == null) return@registerForActivityResult
        thread {
            try {
                // ImageDecoder aplica la orientacion EXIF (BitmapFactory no lo hace)
                val fuente = ImageDecoder.createSource(contentResolver, uri)
                val leido = ImageDecoder.decodeBitmap(fuente) { decoder, info, _ ->
                    decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE   // memoria accesible desde C++
                    var muestreo = 1   // reduce imagenes enormes antes de cargarlas
                    while (info.size.width / muestreo > 2048 || info.size.height / muestreo > 2048) muestreo *= 2
                    decoder.setTargetSampleSize(muestreo)
                }
                val bmp = if (leido.config == Bitmap.Config.ARGB_8888) leido
                          else leido.copy(Bitmap.Config.ARGB_8888, false)
                if (ChromaNative.setBackground(bmp)) {
                    runOnUiThread { Toast.makeText(this, "Fondo cargado (${bmp.width}x${bmp.height})", Toast.LENGTH_SHORT).show() }
                } else {
                    runOnUiThread { Toast.makeText(this, "No se pudo cargar la imagen", Toast.LENGTH_SHORT).show() }
                }
            } catch (e: Exception) {
                runOnUiThread { Toast.makeText(this, "Error: ${e.message}", Toast.LENGTH_SHORT).show() }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        imgO = findViewById(R.id.imgOriginal)
        imgM = findViewById(R.id.imgMascara)
        imgP = findViewById(R.id.imgProcesada)
        txtStats = findViewById(R.id.txtEstadisticas)
        txtColor = findViewById(R.id.txtColor)
        viewColor = findViewById(R.id.viewColor)
        txtT1 = findViewById(R.id.txtT1)
        txtT2 = findViewById(R.id.txtT2)
        configurarControles()
        actualizarVisibilidad()
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED)
            iniciarCamara() else pedirCamara.launch(Manifest.permission.CAMERA)
    }

    // ---------------------------------------------------------------- Controles
    @SuppressLint("ClickableViewAccessibility")
    private fun configurarControles() {
        // Vista
        val spVista = findViewById<Spinner>(R.id.spVista)
        spVista.adapter = adaptador(listOf("Original", "Mascara", "Procesada", "Las tres a la vez"))
        spVista.setSelection(3)
        spVista.onItemSelectedListener = seleccion { vista = it; actualizarVisibilidad() }

        // Resolucion
        val spRes = findViewById<Spinner>(R.id.spResolucion)
        spRes.adapter = adaptador(resoluciones.map { "${it.width}x${it.height}" })
        spRes.setSelection(1)
        spRes.onItemSelectedListener = seleccion {
            if (resoluciones[it] != resolucionActual) { resolucionActual = resoluciones[it]; vincularCamara() }
        }

        // Algoritmo
        findViewById<RadioGroup>(R.id.rgAlgoritmo).setOnCheckedChangeListener { _, id ->
            algoritmo = if (id == R.id.rbBinario) 0 else 1
            actualizarUmbrales()
        }

        // Umbrales
        val sb1 = findViewById<SeekBar>(R.id.sbT1)
        val sb2 = findViewById<SeekBar>(R.id.sbT2)
        sb1.setOnSeekBarChangeListener(barra { v -> t1 = v; actualizarUmbrales() })
        sb2.setOnSeekBarChangeListener(barra { v -> t2 = v; actualizarUmbrales() })

        // SIMD / hilos
        findViewById<SwitchCompat>(R.id.swSimd).setOnCheckedChangeListener { _, c -> simd = c }
        val spHilos = findViewById<Spinner>(R.id.spHilos)
        val opcionesHilos = listOf(1, 2, 3, 4, 6, 8)
        spHilos.adapter = adaptador(opcionesHilos.map { "$it hilo(s)" })
        spHilos.setSelection(3)
        spHilos.onItemSelectedListener = seleccion { hilos = opcionesHilos[it] }
        findViewById<SwitchCompat>(R.id.swHilos).setOnCheckedChangeListener { _, c -> multihilo = c }
        findViewById<SwitchCompat>(R.id.swSpawn).setOnCheckedChangeListener { _, c -> crearCadaCuadro = c }

        // Botones
        findViewById<Button>(R.id.btnFondo).setOnClickListener { elegirFondo.launch("image/*") }
        findViewById<Button>(R.id.btnGuardar).setOnClickListener {
            guardarPedido.set(true)
            Toast.makeText(this, "Guardando proximo cuadro...", Toast.LENGTH_SHORT).show()
        }
        findViewById<Button>(R.id.btnBenchmark).setOnClickListener { ejecutarBenchmark() }

        // Tocar cualquiera de las imagenes para elegir el color de referencia
        val tocar = View.OnTouchListener { v, ev ->
            if (ev.action == MotionEvent.ACTION_DOWN) elegirColor(v as ImageView, ev)
            true
        }
        imgO.setOnTouchListener(tocar); imgM.setOnTouchListener(tocar); imgP.setOnTouchListener(tocar)
    }

    /** Muestra los umbrales y, si el nucleo C++ los ajusta (gradual exige T1 < T2), el valor usado. */
    private fun actualizarUmbrales() {
        val gradual = algoritmo == 1
        val t2Usado = if (gradual) maxOf(t2, 1) else t2          // misma regla que hacer_const()
        val t1Usado = if (gradual) minOf(t1, t2Usado - 1) else t1
        txtT1.text = if (t1Usado == t1) "T1 = $t1" else "T1 = $t1 (se usa $t1Usado: debe ser menor que T2)"
        txtT2.text = if (t2Usado == t2) "T2 (T en binario) = $t2" else "T2 (T en binario) = $t2 (se usa $t2Usado)"
    }

    private fun adaptador(items: List<String>) =
        ArrayAdapter(this, android.R.layout.simple_spinner_dropdown_item, items)

    private fun seleccion(f: (Int) -> Unit) = object : AdapterView.OnItemSelectedListener {
        override fun onItemSelected(p: AdapterView<*>?, v: View?, pos: Int, id: Long) = f(pos)
        override fun onNothingSelected(p: AdapterView<*>?) {}
    }

    private fun barra(f: (Int) -> Unit) = object : SeekBar.OnSeekBarChangeListener {
        override fun onProgressChanged(s: SeekBar?, v: Int, user: Boolean) = f(v)
        override fun onStartTrackingTouch(s: SeekBar?) {}
        override fun onStopTrackingTouch(s: SeekBar?) {}
    }

    private fun actualizarVisibilidad() {
        imgO.visibility = if (vista == 0 || vista == 3) View.VISIBLE else View.GONE
        imgM.visibility = if (vista == 1 || vista == 3) View.VISIBLE else View.GONE
        imgP.visibility = if (vista == 2 || vista == 3) View.VISIBLE else View.GONE
    }

    /** Convierte el toque (pixeles de la pantalla) a coordenadas del bitmap usando la matriz inversa del ImageView. */
    private fun elegirColor(iv: ImageView, ev: MotionEvent) {
        val dr = iv.drawable ?: return
        val inv = Matrix()
        if (!iv.imageMatrix.invert(inv)) return
        val pt = floatArrayOf(ev.x, ev.y)
        inv.mapPoints(pt)
        val x = pt[0].toInt(); val y = pt[1].toInt()
        if (x < 0 || y < 0 || x >= dr.intrinsicWidth || y >= dr.intrinsicHeight) return
        val c = ChromaNative.pickColor(x, y)   // promedio 5x5 del cuadro original
        refR = Color.red(c); refG = Color.green(c); refB = Color.blue(c)
        viewColor.setBackgroundColor(Color.rgb(refR, refG, refB))
        txtColor.text = "RGB($refR,$refG,$refB)"
    }

    // ---------------------------------------------------------------- Camara
    private fun iniciarCamara() {
        val futuro = ProcessCameraProvider.getInstance(this)
        futuro.addListener({ proveedor = futuro.get(); vincularCamara() }, ContextCompat.getMainExecutor(this))
    }

    private fun vincularCamara() {
        val prov = proveedor ?: return
        // Sin esto CameraX prefiere 4:3 y no entrega 1280x720 ni 1920x1080 aunque se pidan
        val es16a9 = resolucionActual.width * 9 == resolucionActual.height * 16
        val aspecto = if (es16a9) AspectRatioStrategy.RATIO_16_9_FALLBACK_AUTO_STRATEGY
                      else AspectRatioStrategy.RATIO_4_3_FALLBACK_AUTO_STRATEGY
        val selectorRes = ResolutionSelector.Builder()
            .setAspectRatioStrategy(aspecto)
            .setResolutionStrategy(ResolutionStrategy(resolucionActual, ResolutionStrategy.FALLBACK_RULE_CLOSEST_HIGHER_THEN_LOWER))
            .build()
        val analisis = ImageAnalysis.Builder()
            .setResolutionSelector(selectorRes)
            .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)   // descarta cuadros si vamos lentos
            .setOutputImageFormat(ImageAnalysis.OUTPUT_IMAGE_FORMAT_RGBA_8888)  // RGBA, igual que nuestro nucleo C++
            .build()
        analisis.setAnalyzer(ejecutorAnalisis) { analizar(it) }
        val camara = if (prov.hasCamera(CameraSelector.DEFAULT_BACK_CAMERA)) CameraSelector.DEFAULT_BACK_CAMERA
                     else CameraSelector.DEFAULT_FRONT_CAMERA
        try {
            prov.unbindAll()
            prov.bindToLifecycle(this, camara, analisis)
        } catch (e: Exception) {
            Toast.makeText(this, "Error de camara: ${e.message}", Toast.LENGTH_LONG).show()
        }
    }

    // ---------------------------------------------------------------- Pipeline por cuadro
    private fun analizar(img: ImageProxy) {
        try {
            if (midiendo) return
            val tInicio = System.nanoTime()

            // 1) ADQUISICION: copiar/girar el cuadro a un arreglo contiguo
            val plano = img.planes[0]
            var buf: ByteBuffer = plano.buffer
            if (!buf.isDirect) {  // JNI necesita un buffer directo
                val d = ByteBuffer.allocateDirect(buf.remaining()); d.put(buf); d.rewind(); buf = d
            }
            val msAdq = ChromaNative.setFrame(buf, img.width, img.height, plano.rowStride, img.imageInfo.rotationDegrees)
            if (msAdq < 0) return
            val w = ChromaNative.width(); val h = ChromaNative.height()
            asegurarBitmaps(w, h)

            // 2) ALGORITMO (lo unico que se mide como "tiempo de procesamiento")
            val nHilos = if (multihilo) hilos else 1
            val msAlg = ChromaNative.process(algoritmo, t1, t2, refR, refG, refB, simd, nHilos, crearCadaCuadro)

            // 3) VISUALIZACION: llenar los bitmaps que se van a mostrar
            val tVis = System.nanoTime()
            val guardar = guardarPedido.getAndSet(false)
            val v = vista
            if (guardar || v == 0 || v == 3) ChromaNative.render(bmpO!!, 0)
            if (guardar || v == 1 || v == 3) ChromaNative.render(bmpM!!, 1)
            if (guardar || v == 2 || v == 3) ChromaNative.render(bmpP!!, 2)
            val msVis = (System.nanoTime() - tVis) / 1e6
            if (guardar) guardarTres()

            // FPS (suavizado exponencial entre cuadros consecutivos)
            val ahora = System.nanoTime()
            if (ultimoCuadroNs != 0L) {
                val dt = (ahora - ultimoCuadroNs) / 1e9
                fps = if (fps == 0.0) 1.0 / dt else fps * 0.9 + 0.1 / dt
            }
            ultimoCuadroNs = ahora
            val msTotal = (ahora - tInicio) / 1e6

            if (ahora - ultimaActualizacionUi > 100_000_000L) {   // refresco de UI ~10 veces/s
                ultimaActualizacionUi = ahora
                val texto = String.format(
                    Locale.US,
                    "Cuadro %dx%d | %s | SIMD:%s | hilos:%d%s\nAlgoritmo: %.2f ms | Adquisicion: %.2f ms | Visualizacion: %.2f ms\nTotal/cuadro: %.2f ms | FPS: %.1f",
                    w, h, if (algoritmo == 0) "binario" else "gradual", if (simd) "si" else "no", nHilos,
                    if (nHilos > 1) (if (crearCadaCuadro) " (crea hilos)" else " (pool)") else "",
                    msAlg, msAdq, msVis, msTotal, fps
                )
                runOnUiThread {
                    txtStats.text = texto
                    imgO.invalidate(); imgM.invalidate(); imgP.invalidate()
                }
            }
        } finally {
            img.close()   // IMPRESCINDIBLE: si no, la camara se queda sin buffers
        }
    }

    private fun asegurarBitmaps(w: Int, h: Int) {
        if (bmpO?.width == w && bmpO?.height == h) return
        bmpO = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        bmpM = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        bmpP = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        runOnUiThread {
            imgO.setImageBitmap(bmpO); imgM.setImageBitmap(bmpM); imgP.setImageBitmap(bmpP)
        }
    }

    // ---------------------------------------------------------------- Guardado (inciso 5)
    private fun guardarTres() {
        val marca = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
        val o = bmpO!!.copy(Bitmap.Config.ARGB_8888, false)
        val m = bmpM!!.copy(Bitmap.Config.ARGB_8888, false)
        val p = bmpP!!.copy(Bitmap.Config.ARGB_8888, false)
        thread {   // se escribe en otro hilo para no frenar la camara
            val ok = ImageSaver.guardarPng(this, o, "original_$marca") and
                    ImageSaver.guardarPng(this, m, "mascara_$marca") and
                    ImageSaver.guardarPng(this, p, "procesada_$marca")
            runOnUiThread {
                Toast.makeText(this, if (ok) "Guardado en Pictures/Laboratorio12" else "Error al guardar", Toast.LENGTH_LONG).show()
            }
        }
    }

    // ---------------------------------------------------------------- Benchmark (inciso 6)
    private fun ejecutarBenchmark() {
        if (midiendo) return
        midiendo = true
        txtStats.text = "Midiendo rendimiento... (puede tardar varios minutos, no cierres la app)"
        thread {
            val resultado = try {
                val csv = ChromaNative.benchmark(30, 8)
                val info = "Modelo: ${Build.MANUFACTURER} ${Build.MODEL}\nABI: ${Build.SUPPORTED_ABIS.joinToString()}\n" +
                        "Nucleos: ${Runtime.getRuntime().availableProcessors()}\nAndroid: ${Build.VERSION.RELEASE}\n" +
                        "SIMD: " + (if (Build.SUPPORTED_ABIS[0].startsWith("arm")) "NEON real" else "NEON traducido a SSE (NEON_2_SSE.h)") + "\n"
                val marca = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
                val ok = ImageSaver.guardarTexto(this, "mediciones_$marca.csv", "text/csv", csv) and
                        ImageSaver.guardarTexto(this, "info_dispositivo_$marca.txt", "text/plain", info)
                if (ok) "Benchmark terminado. Archivos en Download/Laboratorio12/" else "Benchmark terminado, error al guardar"
            } catch (e: Exception) {
                "Error en el benchmark: ${e.message}"
            } finally {
                midiendo = false   // pase lo que pase, se reanuda el analisis de la camara
            }
            // El analisis ya se reanudo: se avisa con un Toast porque la barra de texto se sobrescribe enseguida
            runOnUiThread {
                txtStats.text = resultado
                Toast.makeText(this, resultado, Toast.LENGTH_LONG).show()
            }
        }
    }

    override fun onDestroy() {
        super.onDestroy()
        ejecutorAnalisis.shutdown()
    }
}
