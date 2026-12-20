package br.com.synthhub.app

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.PointerId
import androidx.compose.ui.input.pointer.changedToDownIgnoreConsumed
import androidx.compose.ui.input.pointer.changedToUpIgnoreConsumed
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.imageResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.sign
import kotlin.math.sin

/** Um dedo no palco. O eixo se decide no começo do gesto e não muda: 1 = vertical, 2 = horizontal. */
private class Dedo(val inicio: Offset, var ultimo: Offset, var hora: Long) { val comeco = hora; var eixo = 0 }

private fun eixoDe(total: Offset, folga: Float) = when {
    abs(total.y) > folga && abs(total.y) >= abs(total.x) -> 1
    abs(total.x) > folga && abs(total.x) > abs(total.y) -> 2
    else -> 0
}

class Arraste(val coluna: Int, val posicao: Offset)

/** Arrastar na vertical mexe na coluna sob o dedo; vários dedos, várias colunas.
 *  aoMexer recebe (coluna, deslocamento para cima em px, velocidade em dp/ms). */
@Composable
private fun Modifier.arrastavel(colunas: Int, dedos: MutableMap<Long, Arraste>, aoPegar: (Int) -> Unit, aoMexer: (Int, Float, Float) -> Unit): Modifier {
    val pegar by rememberUpdatedState(aoPegar); val mexer by rememberUpdatedState(aoMexer)
    val quantas by rememberUpdatedState(colunas) // trocar de som no meio de um gesto não pode cortá-lo
    return pointerInput(Unit) {
        val folga = 9.dp.toPx()
        val ativos = HashMap<PointerId, Dedo>()
        val coluna = HashMap<PointerId, Int>()
        awaitPointerEventScope {
            try {
                while (true) for (c in awaitPointerEvent().changes) {
                    if (c.changedToDownIgnoreConsumed()) ativos[c.id] = Dedo(c.position, c.position, c.uptimeMillis)
                    val d = ativos[c.id] ?: continue
                    if (c.changedToUpIgnoreConsumed() || c.isConsumed) { ativos -= c.id; dedos -= c.id.value; continue } // consumido: virou deslize
                    if (d.eixo == 0) {
                        d.eixo = eixoDe(c.position - d.inicio, folga)
                        if (d.eixo == 1) {
                            coluna[c.id] = (d.inicio.x * quantas / size.width).toInt().coerceIn(0, quantas - 1)
                            d.ultimo = c.position; d.hora = c.uptimeMillis
                            pegar(coluna[c.id]!!)
                        }
                    } else if (d.eixo == 1) {
                        val k = coluna[c.id]!!.coerceAtMost(quantas - 1)
                        val dy = d.ultimo.y - c.position.y
                        if (dy != 0f) mexer(k, dy, abs(dy) / density / (c.uptimeMillis - d.hora).coerceAtLeast(1))
                        d.ultimo = c.position; d.hora = c.uptimeMillis
                        dedos[c.id.value] = Arraste(k, c.position)
                        c.consume()
                    }
                }
            } finally { ativos.keys.forEach { dedos -= it.value } }
        }
    }
}

/** Deslizar o palco inteiro para os lados. Fica na moldura parada (não no que se move) e vê o gesto antes dos filhos. */
@Composable
private fun Modifier.deslizavel(aoDeslizar: (Float) -> Unit, aoLargar: (Float) -> Unit): Modifier {
    val deslizar by rememberUpdatedState(aoDeslizar); val largar by rememberUpdatedState(aoLargar)
    return pointerInput(Unit) {
        val folga = 9.dp.toPx()
        var d: Dedo? = null
        var id = PointerId(-1)
        var dedos = 0
        awaitPointerEventScope {
            try {
                while (true) for (c in awaitPointerEvent(PointerEventPass.Initial).changes) {
                    if (c.changedToDownIgnoreConsumed()) {
                        dedos++
                        if (dedos == 1) { id = c.id; d = Dedo(c.position, c.position, c.uptimeMillis) }
                        else if (d?.eixo == 0) d = null // dois dedos: ninguém quer trocar de instrumento
                    }
                    val subiu = c.changedToUpIgnoreConsumed()
                    if (subiu) dedos = (dedos - 1).coerceAtLeast(0)
                    val g = d
                    if (g == null || c.id != id) continue
                    val total = c.position - g.inicio
                    if (g.eixo == 0) g.eixo = eixoDe(total, folga)
                    if (g.eixo == 2) {
                        if (subiu) {
                            val dp = abs(total.x) / density
                            val peteleco = dp > 36f && dp / (c.uptimeMillis - g.comeco).coerceAtLeast(1) > 0.45f
                            largar(if (peteleco) sign(total.x) * 1e6f else total.x)
                        } else deslizar(total.x)
                        c.consume()
                    }
                    if (subiu) d = null
                }
            } finally { if (d?.eixo == 2) largar(0f) }
        }
    }
}

@Composable
fun Palco(ins: Instrumento, modifier: Modifier, abrirSons: () -> Unit, adicionarSf2: () -> Unit) {
    val escopo = rememberCoroutineScope()
    val view = LocalView.current
    val deslize = remember { Animatable(0f) }
    var largura by remember { mutableFloatStateOf(1f) }
    val aoDeslizar: (Float) -> Unit = { x -> escopo.launch { deslize.snapTo(x) } }
    val aoLargar: (Float) -> Unit = { x ->
        escopo.launch {
            if (abs(x) < largura * 0.22f) deslize.animateTo(0f, spring(0.75f, 500f))
            else {
                val novo = ins.vizinho(-sign(x).toInt())
                deslize.animateTo(sign(x) * largura, tween(190))
                view.estalo(forte = true)
                ins.trocar(novo)
                delay(60) // o cartaz cobre a troca até a tela nova chegar
                deslize.snapTo(0f)
            }
        }
    }
    BoxWithConstraints((if (deslize.value != 0f) modifier.clipToBounds() else modifier).deslizavel(aoDeslizar, aoLargar)) {
        largura = constraints.maxWidth + 24f
        Box(Modifier.fillMaxSize().graphicsLayer { translationX = deslize.value }) {
            if (ins.mundo.nativo) PalcoNativo(ins, abrirSons, adicionarSf2)
            else PalcoTela(ins)
        }
        if (deslize.value != 0f) {
            val lado = -sign(deslize.value)
            Box(Modifier.fillMaxSize().graphicsLayer { translationX = deslize.value + lado * largura }, Alignment.Center) {
                Cartaz(ins.vizinho(lado.toInt()), Modifier.fillMaxSize())
            }
        }
    }
}

/** A tela do sintetizador, ao vivo e sensível ao toque: cada quarto dela comanda o controle desenhado ali. */
@Composable
private fun PalcoTela(ins: Instrumento) {
    val view = LocalView.current
    val mundo = ins.mundo
    val dedos = remember { mutableStateMapOf<Long, Arraste>() }
    val restos = remember(mundo) { FloatArray(8) }
    val colunas = mundo.colunasInicio?.takeIf { ins.acesos ushr B.HOME and 1 == 1 } ?: mundo.colunas
    val nitidez = remember { Nitidez() }
    BoxWithConstraints(Modifier.fillMaxSize(), Alignment.Center) {
        val lado = minOf(maxHeight, if (mundo.transporte) maxWidth - 68.dp else maxWidth)
        val curva = RoundedCornerShape(26.dp)
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(lado).shadow(26.dp, curva, spotColor = ins.cor, ambientColor = ins.cor).clip(curva).background(Color.Black)
                .semantics { contentDescription = "Tela do ${mundo.nome}. Arraste para cima ou para baixo em cima de um controle para ajustar." }
                .arrastavel(colunas.size, dedos, aoPegar = { c -> ins.verDica(); restos[c] = 0f; view.estalo(); if (ins.ensinando) ins.girar(colunas[c], 0, "controle ${c + 1} da tela") },
                    aoMexer = { c, dy, vel ->
                        // devagar = ajuste fino, um passo por vez; rápido = atravessa a faixa inteira
                        restos[c] += dy / view.resources.displayMetrics.density / 8f * (1f + ((vel - 0.25f) * 4f).coerceIn(0f, 5f))
                        val passos = restos[c].toInt()
                        if (passos != 0) { restos[c] -= passos; ins.girar(colunas[c], passos, "controle ${c + 1} da tela"); view.estalo() }
                    })) {
                Canvas(Modifier.fillMaxSize()) {
                    nitidez.desenhar(this, ins)
                    val w = size.width / colunas.size
                    for (a in dedos.values) {
                        drawRect(Brush.verticalGradient(listOf(Color.Transparent, ins.cor.copy(alpha = 0.38f), Color.Transparent),
                            a.posicao.y - size.height * 0.45f, a.posicao.y + size.height * 0.45f), Offset(a.coluna * w, 0f), Size(w, size.height),
                            blendMode = BlendMode.Plus)
                        drawRoundRect(Color.White, Offset(a.coluna * w + w * 0.2f, a.posicao.y - 2.dp.toPx()), Size(w * 0.6f, 4.dp.toPx()), CornerRadius(4.dp.toPx()))
                    }
                }
                if (!ins.dicaVista) Dica(ins, colunas.size)
            }
            if (mundo.transporte) {
                Spacer(Modifier.width(12.dp))
                Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    val tocando = ins.tocando
                    val gravando = ins.acesos ushr B.REC and 1 == 1
                    BotaoIcone(if (tocando) Ico.Parar else Ico.Tocar, if (tocando) "Parar" else "Tocar a sequência", tamanho = 56.dp,
                        fundo = if (tocando) ins.cor else Cores.vidroForte, cor = if (tocando) Cores.fundo else Cores.texto) { ins.apertar(B.PLAY, "Tocar") }
                    BotaoIcone(Ico.Gravar, "Gravar", tamanho = 56.dp, fundo = if (gravando) Color(0xFFE5484D) else Cores.vidroForte,
                        cor = if (gravando) Color.White else Color(0xFFFF6B6F)) { ins.apertar(B.REC, "Gravar") }
                }
            }
        }
    }
}

@Composable
private fun Dica(ins: Instrumento, colunas: Int) = Box(Modifier.fillMaxSize().background(Color(0xB3000000)), Alignment.Center) {
    Canvas(Modifier.fillMaxSize()) {
        val w = size.width / colunas
        val s = sin(ins.tempo * 2.4f)
        for (i in 0 until colunas) {
            val y = size.height * (0.5f + 0.3f * sin(ins.tempo * 2.4f + i * 0.7f))
            drawRoundRect(ins.cor.copy(alpha = 0.22f + 0.05f * s), Offset(i * w + 6.dp.toPx(), 10.dp.toPx()), Size(w - 12.dp.toPx(), size.height - 20.dp.toPx()), CornerRadius(18.dp.toPx()))
            drawCircle(ins.cor, 9.dp.toPx(), Offset((i + 0.5f) * w, y))
        }
    }
    Texto("A tela é de tocar.\nArraste para cima e para baixo\nem cada controle.\nPara os lados, troca de instrumento.",
        Modifier.clip(RoundedCornerShape(16.dp)).background(Color(0xD9000000)).padding(14.dp, 12.dp), 14.sp, alinhar = TextAlign.Center)
}

/** Palco dos instrumentos com catálogo: o nome do som e uma harpa de luz, uma coluna por controle. */
@Composable
private fun PalcoNativo(ins: Instrumento, abrirSons: () -> Unit, adicionarSf2: () -> Unit) {
    if (ins.mundo.id == "sf2player" && ins.sons.isEmpty()) {
        Column(Modifier.fillMaxSize().padding(20.dp),
            Arrangement.Center, Alignment.CenterHorizontally) {
            Titulo("Traga os seus sons", 30.sp)
            Texto("Escolha um arquivo SoundFont (.sf2) do aparelho e todos os instrumentos dele aparecem aqui.",
                Modifier.padding(vertical = 14.dp), cor = Cores.suave, alinhar = TextAlign.Center)
            Pilula("Escolher arquivo .sf2", true, ins.cor, aoTocar = adicionarSf2)
        }
        return
    }
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().padding(bottom = 10.dp), verticalAlignment = Alignment.CenterVertically) {
            BotaoIcone(Ico.Esquerda, "Som anterior") { ins.passarSom(-1) }
            Column(Modifier.weight(1f).tocavel("Escolher som", aoTocar = abrirSons).padding(horizontal = 8.dp, vertical = 4.dp),
                horizontalAlignment = Alignment.CenterHorizontally) {
                Titulo(ins.som?.nome ?: "Carregando", 27.sp)
                Texto(ins.som?.categoria.orEmpty(), tamanho = 14.sp, cor = ins.corTexto, linhas = 1)
            }
            BotaoIcone(Ico.Direita, "Próximo som") { ins.passarSom(1) }
        }
        Harpa(ins, Modifier.weight(1f).fillMaxWidth())
    }
}

@Composable
private fun Harpa(ins: Instrumento, modifier: Modifier) {
    val view = LocalView.current
    val nomes = remember(ins.mundo, ins.somAtual) { nomesDosControles(ins.mundo, ins.somAtual) }
    val dedos = remember { mutableStateMapOf<Long, Arraste>() }
    val valores = remember { FloatArray(8) }
    var altura by remember { mutableFloatStateOf(1f) }
    val medidor = rememberTextMeasurer(64)
    val letras = LocalLetras.current
    val estiloNome = TextStyle(fontFamily = letras.corpo, fontWeight = FontWeight.SemiBold, fontSize = 15.sp)
    val estiloValor = TextStyle(fontFamily = letras.titulo, fontWeight = FontWeight.Bold, fontSize = 17.sp)
    Canvas(modifier
        .semantics { contentDescription = "Controles do som: " + nomes.joinToString { it.second } + ". Arraste cada coluna." }
        .arrastavel(nomes.size, dedos,
            aoPegar = { c -> val k = nomes[c.coerceAtMost(nomes.lastIndex)].first; ins.verDica(); valores[k] = ins.estado[23 + k] / 1000f; view.estalo() },
            aoMexer = { c, dy, _ ->
                val (k, nome) = nomes[c.coerceAtMost(nomes.lastIndex)]
                val antes = valores[k]
                valores[k] = (antes + dy / (altura * 0.92f)).coerceIn(0f, 1f)
                if ((antes * 20).toInt() != (valores[k] * 20).toInt()) view.estalo()
                ins.definir(k, valores[k], nome)
            })) {
        altura = size.height
        val t = ins.tempo
        val vao = 7.dp.toPx()
        val w = (size.width - vao * (nomes.size - 1)) / nomes.size
        val raio = CornerRadius(minOf(w / 2, 22.dp.toPx()))
        val ativas = dedos.values.map { it.coluna }.toSet()
        nomes.forEachIndexed { i, (k, nome) ->
            val x = i * (w + vao)
            val ativa = i in ativas
            val v = if (ativa) valores[k] else ins.estado[23 + k] / 1000f
            val forma = Path().apply { addRoundRect(RoundRect(x, 0f, x + w, size.height, raio)) }
            drawPath(forma, Color.White.copy(alpha = if (ativa) 0.17f else 0.1f))
            clipPath(forma) {
                val topo = size.height * (1f - v)
                val onda = (2.dp.toPx() + 9.dp.toPx() * ins.nivel) * (if (v > 0.005f) 1f else 0f)
                val liquido = Path().apply {
                    moveTo(x, size.height)
                    for (p in 0..10) {
                        val px = x + w * p / 10f
                        lineTo(px, topo + onda * sin((px / size.width * 5 * PI).toFloat() + t * 3.1f) * sin(t * 1.3f + i))
                    }
                    lineTo(x + w, size.height); close()
                }
                val propria = ins.cor.gama(i / (nomes.size - 1f))
                val claro = lerp(propria, Color.White, if (ativa) 0.4f else 0.12f + 0.3f * ins.nivel)
                drawPath(liquido, Brush.verticalGradient(listOf(claro, propria.copy(alpha = 0.78f), propria.gama(0.35f).copy(alpha = 0.6f)), topo, size.height))
                // a linha d'água brilha
                if (v > 0.005f) drawRect(Brush.verticalGradient(listOf(Color.White.copy(alpha = 0.75f), Color.Transparent), topo + onda, topo + onda + 7.dp.toPx()),
                    Offset(x, topo + onda), Size(w, 7.dp.toPx()), alpha = 0.7f)
            }
            // o nome sobe pela coluna, sempre legível: escuro sobre a luz, claro sobre o vidro
            val texto = medidor.measure(nome, estiloNome, maxLines = 1)
            val base = size.height - 14.dp.toPx()
            val corteY = size.height * (1f - v)
            fun nomear(cor: Color) = rotate(-90f, Offset(x + w / 2, base)) {
                drawText(texto, cor, Offset(x + w / 2, base - texto.size.height / 2f))
            }
            clipPath(Path().apply { addRect(androidx.compose.ui.geometry.Rect(x, corteY, x + w, size.height)) }) { nomear(Color(0xF0101012)) }
            clipPath(Path().apply { addRect(androidx.compose.ui.geometry.Rect(x, 0f, x + w, corteY)) }) { nomear(Cores.texto) }
            if (ativa) {
                val n = medidor.measure("${(v * 100).toInt()}", estiloValor)
                val y = (corteY - n.size.height - 8.dp.toPx()).coerceAtLeast(8.dp.toPx())
                drawText(n, if (corteY < y + n.size.height) Cores.fundo else Cores.texto, Offset(x + (w - n.size.width) / 2, y))
            }
        }
    }
}

/** Andar pelos sons e as rodas extras (trilha, tempo...) dos sintetizadores com tela. */
@Composable
fun LinhaDeControles(ins: Instrumento, modifier: Modifier = Modifier) {
    val mundo = ins.mundo
    Row(modifier.fillMaxWidth().height(56.dp), Arrangement.spacedBy(8.dp), Alignment.CenterVertically) {
        mundo.passo?.let { p ->
            Row(Modifier.weight(1.9f).fillMaxHeight().clip(CircleShape).background(Cores.vidro), verticalAlignment = Alignment.CenterVertically) {
                if (p.knob >= 0 || p.antes >= 0) BotaoIcone(Ico.Esquerda, "${p.nome} anterior", fundo = Color.Transparent, tamanho = 48.dp) { ins.passarSom(-1) }
                else Spacer(Modifier.width(16.dp))
                Texto(p.nome, Modifier.weight(1f), 16.sp, alinhar = TextAlign.Center, linhas = 1)
                BotaoIcone(Ico.Direita, "Próximo: ${p.nome}", fundo = Color.Transparent, tamanho = 48.dp) { ins.passarSom(1) }
            }
        }
        for (r in mundo.rodas) RodaInfinita(ins, r, Modifier.weight(1f).fillMaxHeight())
    }
}

@Composable
private fun RodaInfinita(ins: Instrumento, roda: Roda, modifier: Modifier) {
    val view = LocalView.current
    var giro by remember(roda) { mutableFloatStateOf(0f) }
    Box(modifier.clip(CircleShape).background(Cores.vidro)
        .semantics { contentDescription = "${roda.nome}: arraste para os lados" }
        .pointerInput(roda) {
            awaitPointerEventScope {
                var resto = 0f
                while (true) for (c in awaitPointerEvent().changes) {
                    if (c.changedToDownIgnoreConsumed()) { resto = 0f; if (ins.ensinando) ins.girar(roda.knob, 0, roda.nome) }
                    else if (c.pressed) {
                        val dx = c.position.x - c.previousPosition.x
                        giro += dx; resto += dx
                        val passos = (resto / 13.dp.toPx()).toInt()
                        if (passos != 0) { resto -= passos * 13.dp.toPx(); ins.girar(roda.knob, passos, roda.nome); view.estalo() }
                    }
                    c.consume()
                }
            }
        }, Alignment.TopCenter) {
        Canvas(Modifier.fillMaxSize()) {
            val n = 13
            for (i in 0 until n) { // estrias de um cilindro visto de lado
                val f = ((i + giro / 13.dp.toPx()) % n + n) % n / n
                val a = (f - 0.5f) * PI.toFloat()
                val luz = kotlin.math.cos(a)
                drawLine(lerp(Color.White, ins.cor, 0.5f).copy(alpha = 0.75f * luz), Offset(size.width * (0.5f + 0.46f * sin(a)), size.height * 0.62f),
                    Offset(size.width * (0.5f + 0.46f * sin(a)), size.height * 0.86f), 2.dp.toPx())
            }
        }
        Texto(roda.nome, Modifier.padding(top = 8.dp), 14.sp, linhas = 1)
    }
}

@Composable
fun Paginas(ins: Instrumento, modifier: Modifier = Modifier) {
    LazyRow(modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        items(ins.mundo.paginas, key = { it.nome }) { p ->
            val acesa = ins.acesos ushr p.botao and 1 == 1
            Pilula(p.nome, acesa, ins.cor, aoSegurar = { ins.segurar(p.botao, it) }) { ins.apertar(p.botao, p.nome) }
        }
    }
}

@Composable
fun Pilula(texto: String, acesa: Boolean, cor: Color, modifier: Modifier = Modifier, aoSegurar: ((Boolean) -> Unit)? = null, aoTocar: () -> Unit) =
    Box(modifier.height(48.dp).tocavel(aoSegurar = aoSegurar, aoTocar = aoTocar).padding(vertical = 4.dp).clip(CircleShape)
        .background(if (acesa) cor else Cores.vidroForte).padding(horizontal = 16.dp), Alignment.Center) {
        Texto(texto, tamanho = 15.sp, cor = if (acesa) Cores.fundo else Cores.texto, peso = FontWeight.SemiBold, linhas = 1)
    }

/** Cartaz de um sintetizador: usado na galeria e ao deslizar de um para outro. */
@Composable
fun Cartaz(m: Mundo, modifier: Modifier = Modifier, ativo: Boolean = false) {
    Column(modifier.clip(RoundedCornerShape(26.dp)).background(lerp(m.cor, Color(0xFF101013), 0.8f))) {
        Box(Modifier.weight(1f).fillMaxWidth().clipToBounds().background(Brush.linearGradient(listOf(m.cor, lerp(m.cor.gama(1f), Color.Black, 0.35f))))) {
            if (m.imagem != null) Image(ImageBitmap.imageResource(m.imagem), null, Modifier.fillMaxSize(), alignment = Alignment.TopCenter,
                contentScale = androidx.compose.ui.layout.ContentScale.Crop, filterQuality = FilterQuality.High)
            else Canvas(Modifier.fillMaxSize()) {
                val n = if (m.id == "sf2player") 5 else 8
                val w = size.width / (n * 1.4f + 0.4f)
                for (i in 0 until n) {
                    val h = size.height * (0.25f + 0.55f * abs(sin(i * 1.7f + m.id.length)))
                    drawRoundRect(Brush.verticalGradient(listOf(Color.White.copy(alpha = 0.9f), Color.White.copy(alpha = 0.12f)), size.height - h, size.height),
                        Offset(w * (0.4f + i * 1.4f), size.height - h), Size(w, h + w), CornerRadius(w / 2))
                }
            }
            if (ativo) Box(Modifier.align(Alignment.TopEnd).padding(10.dp).clip(CircleShape).background(Cores.texto).padding(12.dp, 5.dp)) {
                Texto("Tocando", tamanho = 13.sp, cor = Cores.fundo, peso = FontWeight.SemiBold)
            }
        }
        Column(Modifier.padding(14.dp, 11.dp, 14.dp, 13.dp)) {
            Titulo(m.nome, 20.sp)
            Texto(m.frase + if (m.teste) ". Só para teste." else "", Modifier.padding(top = 2.dp), 13.sp, Cores.texto.copy(alpha = 0.8f), FontWeight.Normal, linhas = 3)
        }
    }
}
