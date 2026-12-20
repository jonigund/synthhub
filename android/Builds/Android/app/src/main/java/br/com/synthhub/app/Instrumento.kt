package br.com.synthhub.app

import android.content.Context
import android.graphics.Bitmap
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import org.json.JSONArray
import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs

class Som(val indice: Int, val nome: String, val categoria: String, val origem: String, val cor: Color)
class Controlador(val id: String, val nome: String, val conectado: Boolean, val ativo: Boolean)

/** Um som guardado no Modo Live. */
class Cena(val nome: String, val firmware: String, val som: String, val cor: Color, val disponivel: Boolean)

/** Retrato do Modo Live. `cenas` usa banco * 8 + opção como chave. */
class AoVivo(val banco: Int = 0, val tocando: Int = -1, val carregando: Boolean = false, val padsNoInstrumento: Boolean = false,
             val erro: String = "", val cenas: Map<Int, Cena> = emptyMap())

enum class Modo(val nome: String) { Teclas("Teclas"), Escala("Escala"), Acordes("Acordes"), Pads("Pads") }

fun <T> JSONArray.lista(f: (JSONObject) -> T): List<T> = List(length()) { f(getJSONObject(it)) }

/** Estado do instrumento e comandos de tocar. Um só, dono de tudo o que a interface mostra. */
class Instrumento(private val contexto: Context) : SensorEventListener {
    private val prefs = contexto.getSharedPreferences("instrumento", Context.MODE_PRIVATE)
    private val mao = Handler(Looper.getMainLooper())

    val mundos: List<Mundo> = mundosPara(JSONArray(Motor.firmwares()).lista { it.getString("id") })
    var mundo by mutableStateOf(mundos.firstOrNull { it.id == Motor.firmwareAtivo() } ?: mundos.first())
        private set
    var aviso by mutableStateOf<String?>(null)

    // --- preferências de tocar ---
    var modo by mutableStateOf(Modo.Teclas); private set
    var tom by mutableIntStateOf(prefs.getInt("tom", 0)); private set
    var escala by mutableIntStateOf(prefs.getInt("escala", 0).coerceIn(ESCALAS.indices)); private set
    var setima by mutableStateOf(prefs.getBoolean("setima", false)); private set
    var oitava by mutableIntStateOf(1)
    var sustentar by mutableStateOf(false); private set
    var inclinar by mutableStateOf(false); private set

    // --- vivo: relido a cada quadro da tela ---
    private val pixels = ByteBuffer.allocateDirect(240 * 240 * 2).order(ByteOrder.nativeOrder())
    private val telas = Array(2) { Bitmap.createBitmap(240, 240, Bitmap.Config.RGB_565) }
    private val luzes = Array(2) { Bitmap.createBitmap(16, 16, Bitmap.Config.ARGB_8888) }
    private val luzCores = IntArray(256)
    private var face = 0
    val tela: Bitmap get() = telas[face]
    val luz: Bitmap get() = luzes[face]
    val estado = IntArray(41)
    val brilho = FloatArray(37)
    val brilhoPad = FloatArray(16)
    /** Onde cada nota está na superfície (0 a 1), para a luz dela subir do lugar certo. */
    val lugar = FloatArray(37) { it / 36f }
    /** Começo e largura da superfície na tela, em px: deitado ela ocupa só um lado. */
    var superficieX = 0f; var superficieLargura = 0f
    var versao by mutableIntStateOf(0); private set
    var tempo by mutableFloatStateOf(0f); private set
    var nivel = 0f; private set
    var acesos by mutableIntStateOf(0); private set
    var meioAcesos by mutableIntStateOf(0); private set
    /** Há sintetizadores que piscam o botão no compasso: ele conta como aceso até um compasso lento depois. */
    var tocando by mutableStateOf(false); private set
    private var ultimoPlay = -9f
    var luzesDasTeclas = 0; private set
    private var ultimoQuadro = 0L

    // --- sons ---
    var sons by mutableStateOf<List<Som>>(emptyList()); private set
    var somAtual by mutableIntStateOf(-1); private set
    var camadas by mutableStateOf(false); private set
    var empilhados by mutableStateOf<Set<Int>>(emptySet()); private set
    var favoritos by mutableStateOf<Set<String>>(emptySet()); private set
    private var versaoDoCatalogo = -1

    val som: Som? get() = sons.getOrNull(somAtual)
    /** A cor do app: a do sintetizador ou, nos que têm catálogo, a do som escolhido. */
    val cor: Color get() = if (mundo.nativo) som?.cor ?: mundo.cor else mundo.cor
    /** Cor clara o bastante para texto sobre fundo escuro. */
    val corTexto: Color get() = lerp(cor, Color.White, 0.35f)

    var controladores by mutableStateOf<List<Controlador>>(emptyList()); private set
    val conectado: Controlador? get() = controladores.firstOrNull { it.conectado && it.ativo }
        ?: controladores.firstOrNull { it.conectado }

    // --- Modo Live ---
    var noLive by mutableStateOf(false); private set
    var live by mutableStateOf(AoVivo()); private set
    private var versaoLive = -1

    fun relerLive() {
        versaoLive = estado[40]
        val j = JSONObject(Motor.live())
        val cenas = HashMap<Int, Cena>()
        j.getJSONArray("cenas").lista {
            cenas[it.getInt("onde")] = Cena(it.getString("nome"), it.getString("firmware"), it.optString("som"), Color(it.optLong("cor").toInt()), it.getBoolean("disponivel"))
        }
        val novo = AoVivo(j.getInt("banco"), j.getInt("tocando"), j.getBoolean("carregando"), j.getBoolean("pads"), j.optString("erro"), cenas)
        if (novo.erro.isNotEmpty() && novo.erro != live.erro) aviso = novo.erro
        live = novo
    }

    fun entrarNoLive() {
        pararDeEnsinar()
        soltarTudo()
        Motor.liveAtivar(true)
        noLive = true
        relerLive()
    }

    fun sairDoLive() {
        soltarTudo()
        Motor.liveAtivar(false)
        noLive = false
        versaoDoCatalogo = -1
        relerLive()
    }

    /** Guarda o som de agora. Devolve false se não deu (o motivo aparece no aviso). */
    fun guardarNoLive(onde: Int, nome: String, substituir: Boolean): Boolean {
        val erro = Motor.liveGuardar(onde, nome, substituir)
        relerLive()
        aviso = erro.ifEmpty { "Guardado no Live: banco ${onde / 8 + 1}, opção ${onde % 8 + 1}" }
        return erro.isEmpty()
    }

    fun mudarLive(erro: String) { relerLive(); if (erro.isNotEmpty()) aviso = erro }

    // --- ensinar controles MIDI ---
    var ensinando by mutableStateOf(false); private set
    var alvo by mutableStateOf<String?>(null); private set
    private var estadoAprender = 0

    private fun aoEntrar() {
        modo = runCatching { Modo.valueOf(prefs.getString("modo-${mundo.id}", null) ?: "Teclas") }.getOrDefault(Modo.Teclas)
        if (modo !in modos) modo = Modo.Teclas
        oitava = mundo.oitava
        versaoDoCatalogo = -1
        somAtual = -1
        sons = emptyList()
        favoritos = prefs.getStringSet("favoritos-${mundo.id}", emptySet()).orEmpty()
        Motor.repetirQuadro()
    }

    val modos: List<Modo> get() = buildList {
        add(Modo.Teclas)
        if (mundo.escalas) { add(Modo.Escala); add(Modo.Acordes) }
        if (mundo.pads) add(Modo.Pads)
    }

    fun trocar(novo: Mundo) {
        if (novo.id == Motor.firmwareAtivo()) { mundo = novo; return }
        soltarTudo()
        val erro = Motor.trocarFirmware(novo.id)
        if (erro.isNotEmpty()) { aviso = erro; return }
        mundo = novo
        prefs.edit().putString("mundo", novo.id).apply()
        aoEntrar()
    }

    fun vizinho(delta: Int): Mundo = mundos[(mundos.indexOf(mundo) + delta).mod(mundos.size)]

    fun quadro(nanos: Long) {
        val nova = Motor.quadro(pixels, estado, luzCores)
        val dt = if (ultimoQuadro == 0L) 0.016f else ((nanos - ultimoQuadro) / 1e9f).coerceIn(0f, 0.1f)
        ultimoQuadro = nanos
        if (nova) {
            face = 1 - face
            pixels.rewind()
            telas[face].copyPixelsFromBuffer(pixels)
            luzes[face].setPixels(luzCores, 0, 16, 0, 0, 16, 16)
            versao++
        }
        val alvoNivel = estado[5] / 1000f
        nivel += (alvoNivel - nivel) * if (alvoNivel > nivel) 0.5f else 1 - Math.pow(0.02, dt.toDouble()).toFloat()
        val queda = Math.pow(0.004, dt.toDouble()).toFloat()
        for (i in 0 until 37) {
            val soando = if (i < 32) estado[2] ushr i and 1 else estado[3] ushr (i - 32) and 1
            brilho[i] = if (soando == 1 || dedosNaNota[i] > 0) 1f else brilho[i] * queda
        }
        for (i in 0 until 16) brilhoPad[i] = if (estado[4] ushr i and 1 == 1) 1f else brilhoPad[i] * queda
        acesos = estado[0]
        meioAcesos = estado[1]
        luzesDasTeclas = estado[38] or estado[39]
        if (acesos ushr B.PLAY and 1 == 1) ultimoPlay = tempo
        tocando = tempo - ultimoPlay < 1.2f
        if (estado[40] != versaoLive) relerLive()
        if (!noLive && !live.carregando) { // dentro do Live o catálogo é o da cena, não o do instrumento
            if (estado[36] != versaoDoCatalogo) relerSons()
            if (mundo.nativo) somAtual = estado[35]
        }
        if (estado[37] != estadoAprender) {
            estadoAprender = estado[37]
            if (estadoAprender >= 2 && ensinando) { aviso = Motor.mensagemAprender(); alvo = null }
        }
        tempo += dt
    }

    private fun relerSons() {
        versaoDoCatalogo = estado[36]
        val j = JSONObject(Motor.sons())
        camadas = j.optBoolean("camadas")
        somAtual = j.optInt("atual", -1)
        val a = j.optJSONArray("sons") ?: JSONArray()
        var i = 0
        sons = a.lista { o ->
            Som(i++, bonito(o.getString("nome")), o.optString("categoria"), o.optString("origem"), Color(o.optLong("cor").toInt()))
        }
        relerCamadas(j)
    }

    /** "CONCERT GRAND" vira "Concert Grand"; siglas curtas (EP, DX) ficam como estão. */
    private fun bonito(n: String): String = if (n != n.uppercase() || mundo.id != "atelier") n
        else n.replace("A A H", "Aah").split(' ').joinToString(" ") { p -> if (p.length <= 2 || p == "Aah") p else p.first() + p.drop(1).lowercase() }

    private fun relerCamadas(j: JSONObject) {
        val e = j.optJSONArray("empilhados") ?: JSONArray()
        empilhados = (0 until e.length()).map { e.getInt(it) }.toSet()
    }

    fun escolherSom(i: Int, ouvir: Boolean) {
        if (i !in sons.indices) return
        Motor.escolherSom(i)
        if (camadas) mao.postDelayed({ relerCamadas(JSONObject(Motor.sons())) }, 250)
        if (ouvir) mao.postDelayed({ for (n in intArrayOf(60, 64, 67)) tocarPor(n, 0.7f, 900) }, 160)
    }

    fun empilhar(i: Int) {
        Motor.empilharSom(i)
        mao.postDelayed({ relerCamadas(JSONObject(Motor.sons())) }, 250)
    }

    fun passarSom(delta: Int) {
        if (mundo.nativo) {
            if (sons.isNotEmpty()) escolherSom((somAtual.coerceAtLeast(0) + delta).mod(sons.size), false)
            return
        }
        val p = mundo.passo ?: return
        when {
            p.knob >= 0 -> girar(p.knob, delta, p.nome)
            delta < 0 -> if (p.antes >= 0) apertar(p.antes, p.nome)
            else -> apertar(p.depois, p.nome)
        }
    }

    fun favoritar(s: Som) {
        favoritos = if (s.nome in favoritos) favoritos - s.nome else favoritos + s.nome
        prefs.edit().putStringSet("favoritos-${mundo.id}", favoritos).apply()
    }

    // --- tocar ---
    private val dedosNaNota = IntArray(37)
    private val presas = BooleanArray(37)

    fun tocar(nota: Int, forca: Float) {
        val i = nota - PRIMEIRA
        if (i !in 0 until 37) return
        if (dedosNaNota[i]++ > 0 || presas[i]) Motor.controle(Motor.TECLA, i, 0f)
        presas[i] = false
        Motor.controle(Motor.TECLA, i, forca.coerceIn(0.05f, 1f))
    }

    fun soltar(nota: Int) {
        val i = nota - PRIMEIRA
        if (i !in 0 until 37 || dedosNaNota[i] == 0) return
        if (--dedosNaNota[i] > 0) return
        if (sustentar) presas[i] = true else Motor.controle(Motor.TECLA, i, 0f)
    }

    private fun tocarPor(nota: Int, forca: Float, ms: Long) {
        tocar(nota, forca)
        mao.postDelayed({ soltar(nota) }, ms)
    }

    fun mudarSustentar(ligado: Boolean) {
        sustentar = ligado
        if (!ligado) for (i in 0 until 37) if (presas[i]) { presas[i] = false; Motor.controle(Motor.TECLA, i, 0f) }
    }

    fun soltarTudo() {
        mudarSustentar(false)
        for (i in 0 until 37) if (dedosNaNota[i] > 0) { dedosNaNota[i] = 0; Motor.controle(Motor.TECLA, i, 0f) }
        modular(0f)
    }

    /** Acorde com um leve arpejo, como uma mão que desce no teclado. Devolve a tarefa para poder cancelar. */
    fun tocarAcorde(a: Acorde, forca: Float): () -> Unit {
        val tocadas = ArrayList<Int>()
        val tarefas = a.notas.mapIndexed { i, n ->
            Runnable { tocar(n, forca); tocadas += n }.also { if (i == 0) it.run() else mao.postDelayed(it, 11L * i) }
        }
        return { tarefas.forEach(mao::removeCallbacks); tocadas.forEach(::soltar); tocadas.clear() }
    }

    fun tocarPad(i: Int, forca: Float) {
        if (ensinar(Motor.PAD, i, "pad ${i + 1}")) return
        Motor.controle(Motor.PAD, i, forca)
    }

    fun modular(v: Float) = Motor.controle(Motor.MOD, 0, v.coerceIn(0f, 1f))

    // --- painel ---
    fun girar(knob: Int, passos: Int, nome: String = "este controle") {
        if (ensinar(Motor.KNOB, knob, nome)) return
        if (passos != 0) Motor.girar(knob, passos)
    }

    fun definir(knob: Int, valor: Float, nome: String) {
        if (ensinar(Motor.KNOB, knob, nome)) return
        Motor.controle(Motor.KNOB, knob, valor.coerceIn(0f, 1f))
    }

    fun apertar(botao: Int, nome: String = "este botão") {
        if (botao < 0 || ensinar(Motor.BOTAO, botao, nome)) return
        if (botao == B.PLAY) ultimoPlay = -9f
        Motor.controle(Motor.BOTAO, botao, 1f)
        mao.postDelayed({ Motor.controle(Motor.BOTAO, botao, 0f) }, 70)
    }

    fun segurar(botao: Int, apertado: Boolean) = Motor.controle(Motor.BOTAO, botao, if (apertado) 1f else 0f)

    // --- ensinar ---
    fun comecarAEnsinar() { soltarTudo(); ensinando = true; alvo = null }
    fun pararDeEnsinar() { ensinando = false; alvo = null; Motor.cancelarAprender() }

    private fun ensinar(tipo: Int, indice: Int, nome: String): Boolean {
        if (!ensinando) return false
        if (alvo == nome) return true
        if (Motor.aprender(tipo, indice)) alvo = nome else aviso = "Conecte um teclado MIDI primeiro"
        return true
    }

    // --- preferências ---
    fun mudarModo(m: Modo) { soltarTudo(); modo = m; prefs.edit().putString("modo-${mundo.id}", m.name).apply() }
    fun mudarTom(t: Int) { soltarTudo(); tom = t; prefs.edit().putInt("tom", t).apply() }
    fun mudarEscala(e: Int) { soltarTudo(); escala = e; prefs.edit().putInt("escala", e).apply() }
    fun mudarSetima(s: Boolean) { setima = s; prefs.edit().putBoolean("setima", s).apply() }

    var dicaVista by mutableStateOf(prefs.getBoolean("dica", false)); private set
    fun verDica() { if (!dicaVista) { dicaVista = true; prefs.edit().putBoolean("dica", true).apply() } }

    fun relerControladores() {
        controladores = JSONArray(Motor.controladores()).lista {
            Controlador(it.getString("id"), it.getString("nome"), it.getBoolean("conectado"), it.getBoolean("ativo"))
        }
    }

    // --- inclinar o aparelho = roda de modulação ---
    private val sensores = contexto.getSystemService(Context.SENSOR_SERVICE) as SensorManager
    private var repouso = Float.NaN
    private var ultimaModulacao = -1f
    val temInclinacao: Boolean get() = sensores.getDefaultSensor(Sensor.TYPE_GRAVITY) != null

    fun mudarInclinar(ligado: Boolean) {
        inclinar = ligado
        repouso = Float.NaN
        sensores.unregisterListener(this)
        if (ligado) sensores.registerListener(this, sensores.getDefaultSensor(Sensor.TYPE_GRAVITY), SensorManager.SENSOR_DELAY_GAME)
        else modular(0f)
    }

    override fun onSensorChanged(e: SensorEvent) {
        val z = e.values[2]
        if (repouso.isNaN()) repouso = z
        val v = ((abs(z - repouso) - 0.8f) / 4.5f).coerceIn(0f, 1f)
        if (abs(v - ultimaModulacao) > 0.012f) { ultimaModulacao = v; modular(v) }
    }

    override fun onAccuracyChanged(s: Sensor?, a: Int) = Unit

    // por último: voltar ao instrumento da outra vez usa quase tudo o que foi declarado acima
    init {
        prefs.getString("mundo", null)?.let { id -> mundos.firstOrNull { it.id == id }?.let { if (it.id != mundo.id) trocar(it) } }
        aoEntrar()
    }
}
