package br.com.synthhub.app

import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

class SynthHubActivity : ComponentActivity() {
    private lateinit var ins: Instrumento

    override fun onCreate(estado: Bundle?) {
        super.onCreate(estado)
        enableEdgeToEdge()
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        ins = Instrumento(applicationContext)
        val letras = Letras(assets)
        setContent { CompositionLocalProvider(LocalLetras provides letras) { App(ins); Abertura() } }
    }

    override fun onStart() { super.onStart(); Motor.ligarAudio() }

    override fun onStop() {
        ins.soltarTudo()
        ins.mudarInclinar(false)
        Motor.desligarAudio()
        super.onStop()
    }

    /** Instrumento ocupa a tela toda; as barras do sistema voltam puxando da borda. */
    override fun onWindowFocusChanged(foco: Boolean) {
        super.onWindowFocusChanged(foco)
        if (foco) WindowCompat.getInsetsController(window, window.decorView).apply {
            systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            hide(WindowInsetsCompat.Type.systemBars())
        }
    }
}

private enum class Aberta { Nada, Instrumentos, Sons, Tom, Ajustes, EnviarLive }

@Composable
private fun App(ins: Instrumento) {
    var aberta by rememberSaveable { mutableStateOf(Aberta.Nada) }
    var expandido by rememberSaveable { mutableStateOf(false) }
    var versaoBibliotecas by remember { mutableIntStateOf(0) }
    val contexto = LocalContext.current
    val escopo = rememberCoroutineScope()
    val fechar = { aberta = Aberta.Nada }

    val escolher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) escopo.launch {
            ins.aviso = "Lendo a biblioteca"
            val (erro, caminho) = withContext(Dispatchers.IO) { trazerSf2(contexto, uri) }
            if (erro.isNotEmpty()) ins.aviso = erro
            else {
                versaoBibliotecas++
                if (caminho != null) Motor.abrirBiblioteca(caminho)
                ins.mundos.firstOrNull { it.id == "sf2player" }?.let(ins::trocar)
                ins.aviso = "Biblioteca pronta"
                fechar()
            }
        }
    }
    val adicionar = { escolher.launch(arrayOf("*/*")) }

    LaunchedEffect(Unit) { while (true) withFrameNanos { ins.quadro(it) } }
    LaunchedEffect(Unit) { while (true) { ins.relerControladores(); delay(1500) } }
    LaunchedEffect(ins.aviso) { if (ins.aviso != null) { delay(3500); ins.aviso = null } }

    if (ins.noLive) {
        Box(Modifier.fillMaxSize().background(Cores.fundo)) {
            TelaLive(ins)
            Avisos(ins, Modifier.align(Alignment.TopCenter).padding(top = 8.dp))
        }
        return
    }
    Box(Modifier.fillMaxSize().background(Cores.fundo)) {
        Fundo(ins)
        BoxWithConstraints(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.displayCutout).padding(12.dp, 8.dp)) {
        val alto = maxHeight; val largo = maxWidth
        val paisagem = largo > alto
        val baixo = !paisagem && alto < 660.dp // celular pequeno: o teclado vem antes dos acessórios
        val superficie: @Composable (Modifier) -> Unit = { m ->
            Superficie(ins, m, paisagem, baixo, expandido, { expandido = !expandido }, { aberta = Aberta.Tom })
        }
        val cabecalho: @Composable () -> Unit = { Cabecalho(ins, { aberta = Aberta.Instrumentos }, { aberta = Aberta.Ajustes }, { aberta = Aberta.EnviarLive }) }
        val palco: @Composable (Modifier) -> Unit = { m -> Palco(ins, m, { aberta = Aberta.Sons }, adicionar) }
            if (paisagem) Row(Modifier.fillMaxSize(), Arrangement.spacedBy(16.dp)) {
                AnimatedVisibility(!expandido) {
                    Column(Modifier.width((largo * 0.44f).coerceAtMost(alto * 1.05f)).fillMaxHeight(), Arrangement.spacedBy(6.dp)) {
                        cabecalho()
                        palco(Modifier.weight(1f).fillMaxWidth())
                        if (!ins.mundo.nativo) LinhaDeControles(ins)
                    }
                }
                Column(Modifier.weight(1f).fillMaxHeight(), Arrangement.spacedBy(6.dp)) {
                    if (!expandido && ins.mundo.paginas.isNotEmpty()) Paginas(ins)
                    superficie(Modifier.weight(1f).fillMaxWidth())
                }
            } else Column(Modifier.fillMaxSize(), Arrangement.spacedBy(8.dp)) {
                cabecalho()
                AnimatedVisibility(!expandido) {
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        val resto = (if (ins.mundo.nativo) 176.dp else 296.dp) - (if (baixo) 52.dp else 0.dp) + 130.dp
                        palco(Modifier.fillMaxWidth().height(minOf(alto * if (ins.mundo.nativo) 0.45f else 0.39f, alto - resto).coerceAtLeast(140.dp)))
                        if (!ins.mundo.nativo) LinhaDeControles(ins)
                        if (ins.mundo.paginas.isNotEmpty()) Paginas(ins)
                    }
                }
                superficie(Modifier.weight(1f).fillMaxWidth())
            }
            Avisos(ins, Modifier.align(Alignment.TopCenter))
        }
        Box(Modifier.fillMaxSize().imePadding()) {
            Galeria(ins, aberta == Aberta.Instrumentos, fechar)
            Sons(ins, aberta == Aberta.Sons, fechar) { aberta = Aberta.Ajustes }
            Tom(ins, aberta == Aberta.Tom, fechar)
            Ajustes(ins, aberta == Aberta.Ajustes, fechar, adicionar, versaoBibliotecas)
            EnviarParaOLive(ins, aberta == Aberta.EnviarLive, fechar)
        }
    }
}

@Composable
private fun Cabecalho(ins: Instrumento, abrirInstrumentos: () -> Unit, abrirAjustes: () -> Unit, enviarLive: () -> Unit) = BoxWithConstraints {
    val apertado = maxWidth < 420.dp
    Row(Modifier.fillMaxWidth().height(52.dp), Arrangement.spacedBy(if (apertado) 6.dp else 8.dp), Alignment.CenterVertically) {
        Row(Modifier.weight(1f).tocavel("${ins.mundo.nome}. Trocar de instrumento", aoTocar = abrirInstrumentos).height(52.dp),
            Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
            Box(Modifier.clip(RoundedCornerShape(14.dp)).background(ins.cor).padding(11.dp)) { Icone(Ico.Grade, Cores.fundo, 20.dp) }
            Titulo(ins.mundo.nome, if (apertado) 20.sp else 26.sp)
        }
        if (!apertado) ins.conectado?.let { c ->
            Row(Modifier.clip(CircleShape).background(Cores.vidro).padding(12.dp, 8.dp), Arrangement.spacedBy(8.dp), Alignment.CenterVertically) {
                Icone(Ico.Cabo, ins.corTexto, 18.dp)
                Texto(c.nome.take(14), tamanho = 14.sp, linhas = 1)
            }
        }
        BotaoIcone(Ico.Mais, "Enviar este som para o Live", tamanho = 46.dp, aoTocar = enviarLive)
        Pilula("Live", true, ins.cor) { ins.entrarNoLive() }
        BotaoIcone(Ico.Ajustes, "Ajustes", tamanho = 46.dp, aoTocar = abrirAjustes)
    }
}

@Composable
private fun Avisos(ins: Instrumento, modifier: Modifier) = Column(modifier, horizontalAlignment = Alignment.CenterHorizontally) {
    AnimatedVisibility(ins.ensinando, enter = fadeIn(), exit = fadeOut()) {
        Row(Modifier.clip(RoundedCornerShape(26.dp)).background(Cores.texto).padding(18.dp, 6.dp, 8.dp, 6.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
            Texto(ins.alvo?.let { "Agora mexa no teclado: $it" } ?: "Toque num controle da tela", Modifier.weight(1f, false), cor = Cores.fundo)
            Pilula("Pronto", true, ins.cor) { ins.pararDeEnsinar() }
        }
    }
    AnimatedVisibility(ins.aviso != null, enter = fadeIn(), exit = fadeOut()) {
        var ultimo by remember { mutableStateOf("") }
        ins.aviso?.let { ultimo = it }
        Box(Modifier.padding(top = 6.dp).clip(CircleShape).background(Cores.texto).padding(20.dp, 13.dp)) { Texto(ultimo, cor = Cores.fundo) }
    }
}

/** Copia o arquivo escolhido para uma área temporária e entrega ao motor. Devolve (erro, caminho final). */
private fun trazerSf2(contexto: android.content.Context, uri: Uri): Pair<String, String?> = runCatching {
    val nome = contexto.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
        ?.use { if (it.moveToFirst()) it.getString(0) else null }?.substringAfterLast('/') ?: "biblioteca.sf2"
    if (!nome.endsWith(".sf2", true)) return "Escolha um arquivo .sf2" to null
    val pasta = File(contexto.cacheDir, "sf2").apply { deleteRecursively(); mkdirs() }
    val copia = File(pasta, nome)
    try {
        contexto.contentResolver.openInputStream(uri)!!.use { e -> copia.outputStream().use { e.copyTo(it) } }
        val antes = org.json.JSONArray(Motor.bibliotecas()).lista { it.getString("arquivo") }.toSet()
        val erro = Motor.adicionarBiblioteca(copia.path)
        if (erro.isNotEmpty()) return erro to null
        val depois = org.json.JSONArray(Motor.bibliotecas()).lista { it.getString("arquivo") }
        "" to (depois.firstOrNull { it !in antes } ?: depois.firstOrNull { File(it).name == nome })
    } finally { pasta.deleteRecursively() }
}.getOrElse { "Não foi possível abrir este arquivo" to null }
