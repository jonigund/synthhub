package br.com.synthhub.app

import android.Manifest
import android.content.pm.PackageManager
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.spring
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.Orientation
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.draggable
import androidx.compose.foundation.gestures.rememberDraggableState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rmsl.juce.JuceMidiSupport
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import org.json.JSONArray
import org.json.JSONObject
import java.text.Normalizer

/** Folha que sobe por cima do instrumento. Fecha puxando para baixo, tocando fora ou com Voltar. */
@Composable
fun Folha(aberta: Boolean, titulo: String, fechar: () -> Unit, altura: Float = 0.86f, acao: (@Composable () -> Unit)? = null, conteudo: @Composable () -> Unit) {
    BackHandler(aberta, fechar)
    Box(Modifier.fillMaxSize()) {
        AnimatedVisibility(aberta, enter = fadeIn(), exit = fadeOut()) {
            Box(Modifier.fillMaxSize().background(Color(0x99000000)).pointerInput(Unit) { detectTapGestures { fechar() } })
        }
        AnimatedVisibility(aberta, Modifier.align(Alignment.BottomCenter), enter = slideInVertically(spring(0.86f, 420f)) { it }, exit = slideOutVertically { it }) {
            var puxado by remember { mutableFloatStateOf(0f) }
            Column(Modifier.offset { IntOffset(0, puxado.toInt()) }.widthIn(max = 680.dp).fillMaxWidth().fillMaxHeight(altura)
                .clip(RoundedCornerShape(topStart = 30.dp, topEnd = 30.dp)).background(Cores.folha).pointerInput(Unit) { detectTapGestures { } }) {
                Row(Modifier.fillMaxWidth().draggable(rememberDraggableState { puxado = (puxado + it).coerceAtLeast(0f) }, Orientation.Vertical,
                    onDragStopped = { v -> if (puxado > 220 || v > 1800) fechar() else puxado = 0f })
                    .padding(22.dp, 16.dp, 12.dp, 10.dp), verticalAlignment = Alignment.CenterVertically) {
                    Titulo(titulo, 26.sp, Modifier.weight(1f))
                    acao?.invoke()
                    BotaoIcone(Ico.Fechar, "Fechar", aoTocar = fechar, fundo = Color.Transparent)
                }
                conteudo()
            }
        }
    }
}

// ---------------------------------------------------------------- instrumentos

@Composable
fun Galeria(ins: Instrumento, aberta: Boolean, fechar: () -> Unit) {
    val escopo = rememberCoroutineScope()
    Folha(aberta, "Instrumentos", fechar, 0.94f) {
        LazyVerticalGrid(GridCells.Adaptive(158.dp), contentPadding = PaddingValues(16.dp, 4.dp, 16.dp, 28.dp),
            horizontalArrangement = Arrangement.spacedBy(12.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            items(ins.mundos, key = { it.id }) { m ->
                Cartaz(m, Modifier.height(262.dp).fillMaxWidth().tocavel("Tocar ${m.nome}") {
                    fechar()
                    escopo.launch { delay(120); ins.trocar(m) } // a folha começa a descer antes da carga
                }, ativo = m.id == ins.mundo.id)
            }
        }
    }
}

// ---------------------------------------------------------------- sons

private fun simples(s: String) = Normalizer.normalize(s.lowercase(), Normalizer.Form.NFD).replace(Regex("\\p{M}+"), "")

@OptIn(ExperimentalFoundationApi::class)
@Composable
fun Sons(ins: Instrumento, aberta: Boolean, fechar: () -> Unit, abrirBibliotecas: () -> Unit) {
    var busca by remember { mutableStateOf("") }
    var filtro by remember(ins.mundo) { mutableStateOf<String?>(null) }
    val categorias = remember(ins.sons) { ins.sons.map { it.categoria }.filter { it.isNotEmpty() }.distinct() }
    val lista = remember(ins.sons, busca, filtro, ins.favoritos) {
        val b = simples(busca.trim())
        ins.sons.filter { s ->
            (filtro == null || (filtro == "★" && s.nome in ins.favoritos) || s.categoria == filtro) && (b.isEmpty() || b in simples(s.nome) || b in simples(s.categoria))
        }
    }
    val rolagem = rememberLazyListState()
    LaunchedEffect(aberta) { if (aberta) { val i = lista.indexOfFirst { it.indice == ins.somAtual }; if (i > 3) rolagem.scrollToItem(i - 2) } }
    Folha(aberta, "Sons", fechar, acao = if (ins.mundo.id == "sf2player") { { Pilula("Bibliotecas", false, ins.cor, aoTocar = abrirBibliotecas) } } else null) {
        Row(Modifier.padding(horizontal = 16.dp).fillMaxWidth().clip(CircleShape).background(Cores.vidro).padding(16.dp, 14.dp),
            Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
            Icone(Ico.Lupa, Cores.suave, 20.dp)
            Box(Modifier.weight(1f)) {
                if (busca.isEmpty()) Texto("Buscar entre ${ins.sons.size} sons", cor = Cores.suave, tamanho = 16.sp)
                BasicTextField(busca, { busca = it }, Modifier.fillMaxWidth(), singleLine = true, cursorBrush = SolidColor(ins.cor),
                    textStyle = TextStyle(Cores.texto, 16.sp, FontWeight.Medium, fontFamily = LocalLetras.current.corpo))
            }
            if (busca.isNotEmpty()) Box(Modifier.tocavel("Limpar busca") { busca = "" }) { Icone(Ico.Fechar, Cores.suave, 18.dp) }
        }
        LazyRow(Modifier.padding(vertical = 8.dp), contentPadding = PaddingValues(horizontal = 16.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            item { Pilula("Todos", filtro == null, ins.cor) { filtro = null } }
            item { Pilula("Favoritos", filtro == "★", ins.cor) { filtro = "★" } }
            items(categorias) { c -> Pilula(c, filtro == c, ins.cor) { filtro = if (filtro == c) null else c } }
        }
        if (ins.camadas) Texto("Toque para trocar. Segure para somar até quatro sons.", Modifier.padding(22.dp, 0.dp, 22.dp, 8.dp), 14.sp, Cores.suave, FontWeight.Normal)
        if (lista.isEmpty()) Texto(if (filtro == "★" && busca.isEmpty()) "Toque na estrela de um som para guardá-lo aqui." else "Nenhum som com esse nome.",
            Modifier.padding(22.dp), cor = Cores.suave)
        val view = LocalView.current
        LazyColumn(Modifier.fillMaxSize(), rolagem, PaddingValues(12.dp, 0.dp, 12.dp, 32.dp)) {
            items(lista, key = { it.indice }) { s ->
                val atual = s.indice == ins.somAtual || s.indice in ins.empilhados
                Row(Modifier.fillMaxWidth().clip(RoundedCornerShape(18.dp)).background(if (atual) s.cor else Color.Transparent)
                    .combinedClickable(onLongClick = if (ins.camadas) { { view.estalo(true); ins.empilhar(s.indice) } } else null) { view.estalo(); ins.escolherSom(s.indice, true) }
                    .padding(start = 14.dp), verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(10.dp).clip(CircleShape).background(if (atual) Cores.fundo else s.cor))
                    Texto(s.nome, Modifier.weight(1f).padding(14.dp, 14.dp), 17.sp, if (atual) Cores.fundo else Cores.texto, linhas = 1)
                    Texto(s.categoria, tamanho = 14.sp, cor = if (atual) Cores.fundo else Cores.suave, peso = FontWeight.Normal, linhas = 1)
                    val fav = s.nome in ins.favoritos
                    BotaoIcone(if (fav) Ico.EstrelaCheia else Ico.Estrela, if (fav) "Tirar dos favoritos" else "Favoritar", fundo = Color.Transparent,
                        cor = if (atual) Cores.fundo else if (fav) s.cor else Cores.suave) { ins.favoritar(s) }
                }
            }
        }
    }
}

// ---------------------------------------------------------------- tom e escala

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun Tom(ins: Instrumento, aberta: Boolean, fechar: () -> Unit) = Folha(aberta, "Tom e escala", fechar, 0.6f) {
    LazyColumn(contentPadding = PaddingValues(18.dp, 4.dp, 18.dp, 30.dp)) {
        item {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(4.dp), maxItemsInEachRow = 4) {
                NOTAS.forEachIndexed { i, n ->
                    Box(Modifier.weight(1f).tocavel(aoTocar = { ins.mudarTom(i) }).padding(vertical = 2.dp).clip(RoundedCornerShape(16.dp))
                        .background(if (ins.tom == i) ins.cor else Cores.vidro).padding(vertical = 12.dp), Alignment.Center) {
                        Titulo(n, 20.sp, cor = if (ins.tom == i) Cores.fundo else Cores.texto)
                    }
                }
            }
        }
        item {
            FlowRow(Modifier.padding(top = 18.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                ESCALAS.forEachIndexed { i, e -> Pilula(e.nome, ins.escala == i, ins.cor) { ins.mudarEscala(i) } }
            }
        }
    }
}

// ---------------------------------------------------------------- ajustes

@Composable
private fun Secao(titulo: String, texto: String? = null, conteudo: @Composable () -> Unit) = Column(Modifier.fillMaxWidth().padding(bottom = 30.dp)) {
    Titulo(titulo, 20.sp)
    if (texto != null) Texto(texto, Modifier.padding(top = 4.dp), 14.sp, Cores.suave, FontWeight.Normal)
    Column(Modifier.padding(top = 10.dp)) { conteudo() }
}

@Composable
private fun Linha(titulo: String, detalhe: String? = null, escolhida: Boolean = false, cor: Color = Cores.texto, aoTocar: (() -> Unit)? = null, fim: (@Composable () -> Unit)? = null) =
    Row((if (aoTocar != null) Modifier.tocavel(aoTocar = aoTocar) else Modifier).fillMaxWidth().padding(vertical = 3.dp).clip(RoundedCornerShape(18.dp))
        .background(if (escolhida) cor else Cores.vidro).padding(16.dp, 13.dp), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Texto(titulo, tamanho = 16.sp, cor = if (escolhida) Cores.fundo else Cores.texto)
            if (detalhe != null) Texto(detalhe, tamanho = 13.sp, cor = if (escolhida) Cores.fundo else Cores.suave, peso = FontWeight.Normal)
        }
        fim?.invoke()
    }

private val CURVAS = listOf("Linear", "SMK-37", "Leve", "Firme", "Fixa", "Calibrada")

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun Ajustes(ins: Instrumento, aberta: Boolean, fechar: () -> Unit, adicionarSf2: () -> Unit, versaoBibliotecas: Int) {
    var audio by remember { mutableStateOf(JSONObject()) }
    var curva by remember { mutableIntStateOf(1) }
    var calibrando by remember { mutableStateOf(false) }
    var notas by remember { mutableIntStateOf(0) }
    var mapas by remember { mutableIntStateOf(0) }
    var licencas by remember { mutableStateOf(false) }
    var textos by remember { mutableStateOf<List<String>>(emptyList()) }
    val contexto = LocalContext.current
    val navegador = LocalUriHandler.current
    var removidas by remember { mutableIntStateOf(0) }
    val bibliotecas = remember(aberta, versaoBibliotecas, removidas) { if (aberta) JSONArray(Motor.bibliotecas()).lista { it } else emptyList() }
    LaunchedEffect(aberta) {
        while (aberta) {
            audio = JSONObject(Motor.audio()); curva = Motor.curva(); mapas = Motor.mapeamentos()
            if (calibrando) notas = Motor.notasDaCalibracao()
            delay(700)
        }
        if (calibrando) { calibrando = false; Motor.terminarCalibracao() }
    }
    Folha(aberta, "Ajustes", fechar, 0.94f) {
        LazyColumn(contentPadding = PaddingValues(20.dp, 8.dp, 20.dp, 40.dp)) {
            item {
                Secao("Teclado MIDI", "Ligue por USB e ele aparece sozinho.") {
                    for (c in ins.controladores) Linha(c.nome, if (c.ativo) "Tocando o app" else "Toque para usar este", c.ativo, ins.cor,
                        { Motor.usarControlador(c.id); ins.relerControladores() })
                    BluetoothMidi(ins)
                }
            }
            if (ins.conectado != null) item {
                Secao("Ensinar controles", "Escolha um controle na tela, mexa no botão do seu teclado e os dois ficam ligados. Vale para o ${ins.mundo.nome}.") {
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Pilula("Começar", true, ins.cor) { fechar(); ins.comecarAEnsinar() }
                        if (mapas > 0) Pilula("Esquecer $mapas", false, ins.cor) { Motor.limparMapeamentos(); mapas = Motor.mapeamentos() }
                    }
                }
            }
            if (ins.conectado != null) item {
                Secao("Resposta ao toque", "Quanta força as teclas do seu teclado pedem.") {
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        CURVAS.forEachIndexed { i, n -> if (i < 5 || curva == 5) Pilula(n, curva == i, ins.cor) { Motor.escolherCurva(i); curva = i } }
                    }
                    if (calibrando) Linha("Toque bem leve, depois bem forte", "$notas notas ouvidas", fim = {
                        Pilula("Pronto", true, ins.cor) {
                            calibrando = false
                            ins.aviso = if (Motor.terminarCalibracao()) "Pronto: a resposta agora é a da sua mão" else "Toque mais notas, leves e fortes, e tente de novo"
                        }
                    }) else Linha("Calibrar com a minha mão", aoTocar = { notas = 0; calibrando = true; Motor.comecarCalibracao() })
                }
            }
            item {
                Secao("Saída de som") {
                    if (audio.optBoolean("bluetooth")) Linha("Som por Bluetooth atrasa", "Para tocar ao vivo, use fone com fio ou o alto-falante do aparelho.")
                    val saidas = audio.optJSONArray("saidas") ?: JSONArray()
                    if (saidas.length() > 1) for (i in 0 until saidas.length()) saidas.getString(i).let { s ->
                        Linha(if (s.startsWith("System Default")) "Padrão do aparelho" else s, escolhida = s == audio.optString("saida"), cor = ins.cor, aoTocar = { Motor.escolherSaida(s); audio = JSONObject(Motor.audio()) })
                    }
                    if (audio.optBoolean("ativo")) Linha("Atraso de %.0f ms".format(audio.optDouble("latencia", 0.0)), "${audio.optInt("taxa")} Hz, blocos de ${audio.optInt("buffer")} amostras")
                    else Linha("O som está desligado", "Toque para ligar de novo", aoTocar = { Motor.ligarAudio() })
                    Texto("Se o som falhar, aumente o bloco.", Modifier.padding(top = 12.dp, bottom = 4.dp), 14.sp, Cores.suave, FontWeight.Normal)
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        for (b in intArrayOf(96, 128, 192, 256, 512)) Pilula("$b", audio.optInt("buffer") == b, ins.cor) {
                            if (!Motor.escolherBuffer(b)) ins.aviso = "Este aparelho não aceita blocos de $b"
                            audio = JSONObject(Motor.audio())
                        }
                    }
                }
            }
            item {
                Secao("Bibliotecas de sons", "Arquivos SoundFont (.sf2) para o instrumento Biblioteca.") {
                    for (b in bibliotecas) {
                        val arquivo = b.getString("arquivo")
                        Linha(b.getString("nome"), "${b.getInt("sons")} sons" + b.optString("autor").let { if (it.isNotBlank()) ". ${it.take(60)}" else "" },
                            aoTocar = {
                                Motor.abrirBiblioteca(arquivo)
                                ins.mundos.firstOrNull { it.id == "sf2player" }?.let(ins::trocar)
                                fechar()
                            }, fim = {
                                var certeza by remember { mutableStateOf(false) }
                                Pilula(if (certeza) "Remover?" else "Remover", certeza, Color(0xFFFF8A8D)) {
                                    if (!certeza) certeza = true
                                    else { Motor.removerBiblioteca(arquivo).let { if (it.isNotEmpty()) ins.aviso = it }; removidas++ }
                                }
                            })
                    }
                    Pilula("Adicionar arquivo .sf2", bibliotecas.isEmpty(), ins.cor, aoTocar = adicionarSf2)
                }
            }
            item {
                Secao("Sobre", "Synth Hub ${BuildConfig.VERSION_NAME}. Software livre, licença AGPL-3.0, sem garantia.") {
                    Linha("Licenças e créditos", aoTocar = { licencas = !licencas })
                    Linha("Textos completos das licenças", aoTocar = {
                        textos = if (textos.isNotEmpty()) emptyList() else runCatching {
                            contexto.assets.open("licencas/textos.txt").bufferedReader().use { it.readText() }.split("\n\n")
                        }.getOrDefault(emptyList())
                    })
                    Linha("Código-fonte", "github.com/jonigund/synthhub",
                        aoTocar = { runCatching { navegador.openUri("https://github.com/jonigund/synthhub") } })
                }
            }
            items(textos) { Texto(it, tamanho = 11.sp, cor = Cores.suave, peso = FontWeight.Normal) }
            if (licencas) items(CREDITOS.filter { c -> c.so == null || ins.mundos.any { it.id == c.so } }) { c ->
                Column(Modifier.padding(4.dp, 0.dp, 4.dp, 18.dp)) {
                    Texto(listOf(c.nome, c.versao).filter { it.isNotEmpty() }.joinToString(" "), tamanho = 15.sp)
                    Texto(c.licenca, tamanho = 13.sp, cor = ins.corTexto)
                    Texto(c.texto, tamanho = 13.sp, cor = Cores.suave, peso = FontWeight.Normal)
                }
            }
        }
    }
}

private class Achado(val endereco: String, val nome: String, val estado: Int)

@Composable
private fun BluetoothMidi(ins: Instrumento) {
    val contexto = LocalContext.current
    var procurando by remember { mutableStateOf(false) }
    var achados by remember { mutableStateOf<List<Achado>>(emptyList()) }
    val permissoes = arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
    val pedir = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { r ->
        if (r.values.all { it }) procurando = true else ins.aviso = "Sem a permissão de Bluetooth não dá para procurar o teclado"
    }
    LaunchedEffect(procurando) {
        if (!procurando) return@LaunchedEffect
        val bt = runCatching { JuceMidiSupport.getAndroidBluetoothManager(contexto.applicationContext) }.getOrNull()
        if (bt == null) { ins.aviso = "Ligue o Bluetooth do aparelho e tente de novo"; procurando = false; return@LaunchedEffect }
        try {
            bt.startStopScan(true)
            while (true) {
                achados = bt.midiBluetoothAddresses.map { Achado(it, bt.getHumanReadableStringForBluetoothAddress(it) ?: "Teclado Bluetooth", bt.getBluetoothDeviceStatus(it)) }
                delay(800)
            }
        } finally { runCatching { bt.startStopScan(false) } }
    }
    for (a in achados) Linha(a.nome, listOf("Toque para conectar", "Conectado", "Conectando")[a.estado.coerceIn(0, 2)], a.estado == 1, ins.cor, {
        JuceMidiSupport.getAndroidBluetoothManager(contexto.applicationContext)?.let { bt ->
            if (a.estado == 0) bt.pairBluetoothMidiDevice(a.endereco) else bt.unpairBluetoothMidiDevice(a.endereco)
        }
    })
    Pilula(if (procurando) "Procurando teclados por perto" else "Procurar por Bluetooth", false, ins.cor) {
        if (procurando) procurando = false
        else if (permissoes.all { contexto.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }) procurando = true
        else pedir.launch(permissoes)
    }
}
