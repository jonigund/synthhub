package br.com.synthhub.app

import android.app.Activity
import android.content.pm.ActivityInfo
import android.content.res.Configuration
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.systemGestureExclusion
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.inset
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.input.pointer.changedToDownIgnoreConsumed
import androidx.compose.ui.input.pointer.changedToUpIgnoreConsumed
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalSoftwareKeyboardController
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextMeasurer
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.em
import androidx.compose.ui.unit.sp
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

/** Modo Live: um SMK-37 na tela. Pads de cima = banco; pads de baixo = som. */
@Composable
fun TelaLive(ins: Instrumento) {
    var organizando by remember { mutableStateOf(false) }
    val atividade = LocalContext.current as? Activity
    DisposableEffect(Unit) { // deitado, as 37 teclas têm tamanho de dedo
        val emPe = atividade?.resources?.configuration?.orientation == Configuration.ORIENTATION_PORTRAIT
        atividade?.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        onDispose {
            // aparelho deitado na mesa não sabe para que lado virar: volta como estava e só então libera o giro
            if (emPe) {
                atividade.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_PORTRAIT
                atividade.window.decorView.postDelayed({
                    if (atividade.requestedOrientation == ActivityInfo.SCREEN_ORIENTATION_PORTRAIT)
                        atividade.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_FULL_USER
                }, 1200)
            } else atividade?.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_FULL_USER
        }
    }
    BackHandler { ins.sairDoLive() }
    val live = ins.live
    val cena = live.cenas[live.tocando]
    Column(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.displayCutout).padding(8.dp, 6.dp), Arrangement.spacedBy(6.dp)) {
        Row(Modifier.fillMaxWidth().height(46.dp), Arrangement.spacedBy(10.dp), Alignment.CenterVertically) {
            BotaoIcone(Ico.Fechar, "Sair do Live", tamanho = 46.dp) { ins.sairDoLive() }
            Column(Modifier.weight(1f)) {
                Titulo(cena?.nome ?: "Live", 21.sp, cor = cena?.let { lerp(it.cor, Color.White, 0.45f) } ?: Cores.texto)
                Texto(when {
                    live.carregando -> "Carregando"
                    cena != null -> "Banco ${live.tocando / 8 + 1}, opção ${live.tocando % 8 + 1}. ${nomeDoFirmware(ins, cena.firmware)}"
                    live.cenas.isEmpty() -> "Nada guardado ainda. No instrumento, toque em + para enviar um som."
                    else -> "Em cima, banco. Embaixo, som."
                }, tamanho = 13.sp, cor = Cores.suave, linhas = 1)
            }
            Pilula("Pads no instrumento", live.padsNoInstrumento, Cores.texto) { Motor.livePads(!live.padsNoInstrumento); ins.relerLive() }
            Pilula("Organizar", false, Cores.texto) { organizando = true }
        }
        Smk37(ins, Modifier.weight(1f).fillMaxWidth())
    }
    Organizar(ins, organizando) { organizando = false }
}

private fun nomeDoFirmware(ins: Instrumento, id: String) = ins.mundos.firstOrNull { it.id == id }?.nome ?: id

// ---------------------------------------------------------------- o aparelho

private val NOMES_DOS_BOTOES = arrayOf("FX", "SCALE", "CHORD", "NOTE\nREPEAT", "PARA", "GLOBE", "PATCH", "BT", "ARP",
    "SEQ", "SEQ\nPLAY", "SEQ\nREC", "OCT −", "OCT +", "KNOB\nBANK", "FADER\nBANK", "<", ">")
private val BOTOES_DA_ESQUERDA = intArrayOf(14, 15, 16, 17, 12, 13)
private val BOTOES_DA_DIREITA = intArrayOf(8, 3, 1, 2, 5, 7, 6, 4, 0, 9, 10, 11)
private val BRANCAS_DO_DO = intArrayOf(0, 2, 4, 5, 7, 9, 11)

/** Onde fica cada peça, nas medidas do painel real: 1200 de largura, 300 de altura acima das teclas. */
private class Planta(val w: Float, val h: Float, densidade: Float) {
    val sx = w / 1200f
    /** As teclas ficam com o que sobra, sem virar uma parede em tela alta. */
    private val alturaTeclas = minOf(h * 0.4f, 260 * densidade, 420 * sx).coerceAtLeast(h * 0.28f)
    val sy = minOf((h - alturaTeclas) / 300f, sx * 1.6f)
    val s = minOf(sx, sy)
    val fimDoPainel = 300 * sy
    val teclado = Rect(8 * sx, fimDoPainel + 4 * sy, 1192 * sx, minOf(h, fimDoPainel + 4 * sy + alturaTeclas))
    fun r(x: Float, y: Float, largura: Float, altura: Float) = Rect(x * sx, y * sy, (x + largura) * sx, (y + altura) * sy)
    val rodas = List(2) { r(8f + it * 50, 14f, 44f, 250f) }
    val moldura = r(108f, 4f, 192f, 186f)
    val visor = minOf(moldura.width, moldura.height).let { l -> (l - 10 * s).let { Rect(moldura.center - Offset(it / 2, it / 2), Size(it, it)) } }
    val knobs = List(8) { r(310f + it * 76, 2f, 72f, 96f) }
    val pads = List(16) { r(309f + it % 8 * 76, 102f + it / 8 * 98, 73f, 94f) }
    val faders = List(4) { r(930f + it * 66, 4f, 62f, 148f) }
    val botoes = arrayOfNulls<Rect>(18).also { b ->
        BOTOES_DA_ESQUERDA.forEachIndexed { i, n -> b[n] = r(110f + i % 2 * 96, 196f + i / 2 * 34, 92f, 31f) }
        BOTOES_DA_DIREITA.forEachIndexed { i, n -> b[n] = r(926f + i % 6 * 44.5f, 160f + i / 6 * 69, 42f, 64f) }
    }.requireNoNulls()
    val branca = teclado.width / 22
    val alturaPreta = teclado.height * 0.6f
    fun notaBranca(i: Int) = 12 * (i / 7) + BRANCAS_DO_DO[i % 7]
    fun temPreta(i: Int) = i % 7 != 2 && i % 7 != 6 && i < 21

    /** Tecla (0 a 36) e força sob o dedo. Embaixo na tecla = mais forte. */
    fun tecla(p: Offset): Pair<Int, Float> {
        val x = p.x - teclado.left; val y = (p.y - teclado.top).coerceIn(0f, teclado.height)
        val i = (x / branca).toInt().coerceIn(0, 21)
        if (y < alturaPreta) {
            val dentro = x / branca - i
            val forca = 0.4f + 0.6f * y / alturaPreta
            if (dentro > 0.68f && temPreta(i)) return notaBranca(i) + 1 to forca
            if (dentro < 0.32f && i > 0 && temPreta(i - 1)) return notaBranca(i) - 1 to forca
        }
        return notaBranca(i) to 0.35f + 0.65f * y / teclado.height
    }

    fun peca(p: Offset): Peca? {
        if (p.y >= teclado.top - 3 * sy) return if (p.y <= teclado.bottom) Peca(Motor.TECLA, tecla(p).first) else null
        fun em(l: List<Rect>, tipo: Int) = l.indexOfFirst { it.inflate(3 * s).contains(p) }.let { if (it >= 0) Peca(tipo, it) else null }
        return em(pads, Motor.PAD) ?: em(botoes.toList(), Motor.BOTAO) ?: em(knobs, Motor.KNOB) ?: em(faders, Motor.FADER)
            ?: em(rodas, Motor.PITCH)?.let { Peca(if (it.indice == 0) Motor.PITCH else Motor.MOD, 0) }
    }
}

/** O que um dedo segura. `valor` é a posição do fader ou da roda; `resto`, o giro que ainda não fechou um passo. */
private class Peca(val tipo: Int, var indice: Int) { var valor = 0f; var resto = 0f; var y = 0f }

private class MaosLive(val ins: Instrumento) {
    val giro = FloatArray(8)
    val rodas = FloatArray(2)
    var pads = 0
    var botoes = 0
    var knobs = 0

    fun pegar(planta: Planta, p: Offset, estalo: () -> Unit): Peca? {
        val peca = planta.peca(p) ?: return null
        val i = peca.indice
        peca.y = p.y
        when (peca.tipo) {
            Motor.TECLA -> ins.tocar(PRIMEIRA + i, planta.tecla(p).second)
            Motor.PAD -> { pads = pads or (1 shl i); estalo(); Motor.liveControle(Motor.PAD, i, 0.85f, false); ins.relerLive() }
            Motor.BOTAO -> { botoes = botoes or (1 shl i); estalo(); Motor.controle(Motor.BOTAO, i, 1f) }
            Motor.KNOB -> { knobs = knobs or (1 shl i); estalo() }
            Motor.FADER -> { peca.valor = ins.estado[31 + i] / 1000f; estalo() }
            Motor.MOD -> peca.valor = rodas[1]
        }
        return peca
    }

    fun mover(planta: Planta, peca: Peca, p: Offset, densidade: Float, estalo: () -> Unit) {
        val subiu = peca.y - p.y
        when (peca.tipo) {
            Motor.TECLA -> {
                if (p.y < planta.teclado.top - 24 * densidade) return
                val (nova, forca) = planta.tecla(p)
                if (nova != peca.indice) { ins.soltar(PRIMEIRA + peca.indice); ins.tocar(PRIMEIRA + nova, forca); peca.indice = nova }
            }
            Motor.KNOB -> {
                peca.resto += subiu / densidade / 5f
                val passos = peca.resto.toInt()
                if (passos != 0) {
                    peca.resto -= passos
                    giro[peca.indice] += passos.toFloat()
                    Motor.liveControle(Motor.KNOB, peca.indice, passos.toFloat(), true)
                    estalo()
                }
            }
            Motor.FADER -> {
                peca.valor = (peca.valor + subiu / (planta.faders[0].height * 0.72f)).coerceIn(0f, 1f)
                Motor.controle(Motor.FADER, peca.indice, peca.valor)
            }
            Motor.PITCH, Motor.MOD -> {
                val pitch = peca.tipo == Motor.PITCH
                peca.valor = (peca.valor + subiu / (planta.rodas[0].height * if (pitch) 0.35f else 0.7f)).coerceIn(if (pitch) -1f else 0f, 1f)
                rodas[if (pitch) 0 else 1] = peca.valor
                Motor.controle(peca.tipo, 0, peca.valor)
            }
        }
        peca.y = p.y
    }

    fun soltar(peca: Peca) {
        val i = peca.indice
        when (peca.tipo) {
            Motor.TECLA -> ins.soltar(PRIMEIRA + i)
            Motor.PAD -> { pads = pads and (1 shl i).inv(); Motor.liveControle(Motor.PAD, i, 0f, false) }
            Motor.BOTAO -> { botoes = botoes and (1 shl i).inv(); Motor.controle(Motor.BOTAO, i, 0f) }
            Motor.KNOB -> knobs = knobs and (1 shl i).inv()
            Motor.PITCH -> { rodas[0] = 0f; Motor.controle(Motor.PITCH, 0, 0f) } // a roda de pitch volta ao centro
        }
    }
}

@Composable
private fun Smk37(ins: Instrumento, modifier: Modifier) {
    val view = LocalView.current
    val densidade = LocalDensity.current.density
    val medidor = rememberTextMeasurer(320)
    val letras = LocalLetras.current
    val nitidez = remember { Nitidez() }
    val maos = remember { MaosLive(ins) }
    val live = ins.live
    BoxWithConstraints(modifier) {
        val planta = remember(constraints) { Planta(constraints.maxWidth.toFloat(), constraints.maxHeight.toFloat(), densidade) }
        Canvas(Modifier.fillMaxSize().systemGestureExclusion().pointerInput(planta) {
            val dedos = HashMap<Long, Peca>()
            val estalo = { view.estalo() }
            awaitPointerEventScope {
                try {
                    while (true) for (c in awaitPointerEvent().changes) {
                        val id = c.id.value
                        if (c.changedToDownIgnoreConsumed()) maos.pegar(planta, c.position, estalo)?.let { dedos[id] = it }
                        else if (c.changedToUpIgnoreConsumed()) dedos.remove(id)?.let(maos::soltar)
                        else if (c.pressed) dedos[id]?.let { peca ->
                            for (h in c.historical) maos.mover(planta, peca, h.position, densidade, estalo)
                            maos.mover(planta, peca, c.position, densidade, estalo)
                        }
                        c.consume()
                    }
                } finally { dedos.values.forEach(maos::soltar) }
            }
        }) {
            ins.tempo
            val corpo = TextStyle(fontFamily = letras.corpo, fontWeight = FontWeight.SemiBold)
            desenharSmk(planta, ins, maos, medidor, corpo)
            inset(planta.visor.left, planta.visor.top, size.width - planta.visor.right, size.height - planta.visor.bottom) { nitidez.desenhar(this, ins) }
        }
        // leitores de tela: cada pad é um botão com nome; o toque comum passa direto para o desenho
        for (i in 0 until 16) {
            val r = planta.pads[i]
            val nome = when {
                live.padsNoInstrumento -> "Pad ${i + 1}"
                i < 8 -> "Banco ${i + 1}" + if (live.banco == i) ", mostrado" else ""
                else -> "Opção ${i - 7}: " + (live.cenas[live.banco * 8 + i - 8]?.nome ?: "vazia") + if (live.tocando == live.banco * 8 + i - 8) ", tocando" else ""
            }
            Box(Modifier.offset { androidx.compose.ui.unit.IntOffset(r.left.toInt(), r.top.toInt()) }
                .size((r.width / densidade).dp, (r.height / densidade).dp)
                .semantics {
                    contentDescription = nome; role = Role.Button
                    onClick { Motor.liveControle(Motor.PAD, i, 0.85f, false); Motor.liveControle(Motor.PAD, i, 0f, false); ins.relerLive(); true }
                })
        }
    }
}

private val BORRACHA = Color(0xFF1A1A1E)
private val TINTA = Color(0xFFD9D6CE)

private fun DrawScope.caixa(r: Rect, pincel: Brush, raio: Float) = drawRoundRect(pincel, r.topLeft, r.size, CornerRadius(raio))
private fun DrawScope.caixa(r: Rect, cor: Color, raio: Float, traco: Float = 0f) =
    drawRoundRect(cor, r.topLeft, r.size, CornerRadius(raio), style = if (traco > 0) Stroke(traco) else androidx.compose.ui.graphics.drawscope.Fill)

private fun DrawScope.escrever(medidor: TextMeasurer, texto: String, estilo: TextStyle, r: Rect, cor: Color, linhas: Int = 1, emBaixo: Boolean = false) {
    if (r.width < 4 || r.height < 4) return
    fun medir(escala: Float) = medidor.measure(texto, estilo.copy(textAlign = TextAlign.Center, lineHeight = 1.1.em, fontSize = estilo.fontSize * escala),
        TextOverflow.Ellipsis, maxLines = linhas, constraints = Constraints(minWidth = r.width.toInt(), maxWidth = r.width.toInt()))
    // encolhe até a palavra mais longa caber inteira: nada de quebrar "Concert" no meio
    val palavra = texto.split(' ', '\n').maxOf { medidor.measure(it, estilo, softWrap = false, maxLines = 1).size.width }
    val escala = (r.width.toInt() / (palavra + 1f)).coerceIn(0.62f, 1f)
    var t = medir(escala)
    if (t.hasVisualOverflow || t.isLineEllipsized(t.lineCount - 1)) t = medir(maxOf(0.62f, escala * 0.85f))
    drawText(t, cor, Offset(r.left, if (emBaixo) r.bottom - t.size.height else r.top + (r.height - t.size.height) / 2))
}

private fun DrawScope.desenharSmk(pl: Planta, ins: Instrumento, maos: MaosLive, medidor: TextMeasurer, corpo: TextStyle) {
    val s = pl.s
    val live = ins.live
    val cena = live.cenas[live.tocando]
    val acento = cena?.cor ?: ins.cor
    // letra proporcional ao painel, mas nunca pequena demais nem enorme
    fun letra(unidades: Float, minimo: Float, maximo: Float) = (unidades * s / density / fontScale).coerceIn(minimo, maximo).sp
    val miudo = corpo.copy(fontSize = letra(10.5f, 7.5f, 13f))
    val rotulo = corpo.copy(fontSize = letra(13f, 9f, 15f))

    // chapa de alumínio escuro
    val chapa = Rect(0f, 0f, size.width, pl.teclado.bottom)
    caixa(chapa, Brush.verticalGradient(listOf(Color(0xFF3A3B40), Color(0xFF232428), Color(0xFF17181B)), 0f, pl.fimDoPainel), 14 * s)
    caixa(chapa, Color(0x33FFFFFF), 14 * s, 1.dp.toPx())
    drawLine(Color(0x40FFFFFF), Offset(14 * s, 1.5f), Offset(size.width - 14 * s, 1.5f), 1.dp.toPx())

    // visor
    caixa(pl.moldura, Color(0xFF060607), 9 * s)
    caixa(pl.moldura, lerp(acento, Color.Black, 0.45f).copy(alpha = 0.6f), 9 * s, 1.2f * s)

    // rodas
    pl.rodas.forEachIndexed { i, r ->
        val corpoDaRoda = Rect(r.left, r.top, r.right, r.bottom - 22 * pl.sy)
        caixa(corpoDaRoda, Color(0xFF08080A), 9 * s)
        val dentro = corpoDaRoda.deflate(4 * s)
        caixa(dentro, Brush.verticalGradient(listOf(Color(0xFF101013), Color(0xFF4A4B52), Color(0xFF101013)), dentro.top, dentro.bottom), 6 * s)
        val v = maos.rodas[i]
        for (k in -6..6) { // estrias que andam com a roda
            val a = (k / 6.5f - (if (i == 0) v else v * 2 - 1) * 0.5f) * PI.toFloat() / 2
            if (a !in -1.5f..1.5f) continue
            val y = dentro.center.y + sin(a) * dentro.height / 2
            drawLine(Color.Black.copy(alpha = 0.6f * cos(a)), Offset(dentro.left, y), Offset(dentro.right, y), 1.6f * s)
        }
        val y = if (i == 0) dentro.center.y - v * dentro.height * 0.4f else dentro.bottom - 8 * s - v * (dentro.height - 16 * s)
        drawLine(lerp(acento, Color.White, 0.4f), Offset(dentro.left + 4 * s, y), Offset(dentro.right - 4 * s, y), 4 * s, StrokeCap.Round)
        escrever(medidor, if (i == 0) "PITCH" else "MOD", miudo, Rect(r.left - 4 * s, r.bottom - 20 * pl.sy, r.right + 4 * s, r.bottom), TINTA)
    }

    // knobs com anel de LEDs
    val posicaoConhecida = (cena?.firmware ?: ins.mundo.id).let { it == "atelier" || it == "sf2player" }
    pl.knobs.forEachIndexed { i, r ->
        val raio = minOf(r.width * 0.36f, r.height * 0.33f)
        val c = Offset(r.center.x, r.top + r.height * 0.42f)
        val fixa = posicaoConhecida || i == 4
        val v = ins.estado[23 + i].coerceIn(0, 1000) / 1000f
        val angulo = if (fixa) 135f + 270f * v else 270f + maos.giro[i] * 12f
        val mexendo = maos.knobs ushr i and 1 == 1
        for (k in 0..14) {
            val a = Math.toRadians((135 + k * 270 / 14f).toDouble())
            val acesa = if (fixa) k / 14f <= v + 0.01f else mexendo
            drawCircle(if (acesa) acento else Color(0x2EFFFFFF), 1.9f * s, c + Offset(cos(a).toFloat(), sin(a).toFloat()) * (raio * 1.3f))
        }
        drawCircle(Color(0x99000000), raio * 1.08f, c + Offset(0f, 2.5f * s))
        drawCircle(Brush.radialGradient(listOf(Color(0xFF5C5D64), Color(0xFF232429), Color(0xFF0E0E10)), c - Offset(raio * 0.35f, raio * 0.45f), raio * 1.5f), raio, c)
        drawCircle(Color(0x30FFFFFF), raio * 0.74f, c, style = Stroke(1f * s))
        val a = Math.toRadians(angulo.toDouble()); val d = Offset(cos(a).toFloat(), sin(a).toFloat())
        drawLine(if (mexendo) lerp(acento, Color.White, 0.5f) else Color.White, c + d * (raio * 0.45f), c + d * (raio * 0.88f), 3 * s, StrokeCap.Round)
        escrever(medidor, if (i == 4 && !posicaoConhecida) "K5 VOL" else "K${i + 1}", miudo, Rect(r.left, r.bottom - 18 * pl.sy, r.right, r.bottom), TINTA)
    }

    // pads
    caixa(Rect(pl.pads[0].left - 5 * s, pl.pads[0].top - 5 * s, pl.pads[7].right + 5 * s, pl.pads[15].bottom + 4 * s), Color(0xFF08080A), 10 * s)
    for (i in 0 until 16) desenharPad(pl.pads[i], i, ins, maos, medidor, corpo, s, acento)

    // faders
    pl.faders.forEachIndexed { i, r ->
        val v = ins.estado[31 + i] / 1000f
        val trilho = Rect(r.center.x - 4 * s, r.top + 15 * pl.sy, r.center.x + 4 * s, r.bottom - 24 * pl.sy)
        for (k in 0..10) {
            val y = trilho.top + trilho.height * k / 10f
            drawLine(Color(0x4DFFFFFF), Offset(trilho.left - (if (k % 5 == 0) 13 else 9) * s, y), Offset(trilho.left - 5 * s, y), 1.2f * s)
        }
        caixa(trilho, Color(0xFF050506), 4 * s)
        val y = trilho.bottom - trilho.height * v
        drawRoundRect(acento, Offset(trilho.left + 2 * s, y), Size(4 * s, trilho.bottom - y), CornerRadius(2 * s))
        val cabo = Rect(r.center.x - 17 * s, y - 11 * s, r.center.x + 17 * s, y + 11 * s)
        caixa(cabo.translate(0f, 2.5f * s), Color(0x99000000), 4 * s)
        caixa(cabo, Brush.verticalGradient(listOf(Color(0xFF6A6B72), Color(0xFF2B2C31), Color(0xFF4A4B52)), cabo.top, cabo.bottom), 4 * s)
        drawLine(Color.White, Offset(cabo.left + 3 * s, y), Offset(cabo.right - 3 * s, y), 2 * s)
        escrever(medidor, "F${i + 1}", miudo, Rect(r.left, r.bottom - 14 * pl.sy, r.right, r.bottom + 2 * pl.sy), TINTA)
    }

    // botões
    pl.botoes.forEachIndexed { i, r ->
        val apertado = maos.botoes ushr i and 1 == 1
        val luz = if (ins.acesos ushr i and 1 == 1) 1f else if (ins.meioAcesos ushr i and 1 == 1) 0.45f else 0f
        val b = if (apertado) r.translate(0f, 1.5f * s) else r
        if (!apertado) caixa(r.translate(0f, 2.5f * s), Color(0x99000000), 6 * s)
        caixa(b, Brush.verticalGradient(if (apertado) listOf(Color(0xFF1B1B1F), Color(0xFF2A2B30)) else listOf(Color(0xFF45464C), BORRACHA), b.top, b.bottom), 6 * s)
        caixa(b, Color(0x26FFFFFF), 6 * s, 1f * s)
        val corDaLuz = lerp(Color(0xFF060607), if (i == B.REC) Color(0xFFFF5A5F) else lerp(acento, Color.White, 0.25f), luz)
        val deitado = r.width > r.height * 1.6f
        val led = if (deitado) Rect(b.left + 6 * s, b.center.y - 6 * s, b.left + 10 * s, b.center.y + 6 * s)
            else Rect(b.center.x - 9 * s, b.top + 8 * pl.sy, b.center.x + 9 * s, b.top + 8 * pl.sy + 4 * s)
        if (luz > 0) caixa(led.inflate(3 * s), corDaLuz.copy(alpha = 0.3f), 5 * s)
        caixa(led, corDaLuz, 2 * s)
        val area = if (deitado) Rect(led.right + 1 * s, b.top, b.right - 2 * s, b.bottom) else Rect(b.left, led.bottom, b.right, b.bottom)
        escrever(medidor, if (deitado) NOMES_DOS_BOTOES[i].replace('\n', ' ') else NOMES_DOS_BOTOES[i], miudo, area, TINTA, 2)
    }

    // teclas
    val t = pl.teclado
    caixa(Rect(t.left, t.top - 3 * pl.sy, t.right, t.bottom), Color(0xFF050506), 3 * s)
    fun acesa(n: Int) = n < 32 && ins.luzesDasTeclas ushr n and 1 == 1
    for (i in 0 until 22) {
        val n = pl.notaBranca(i)
        val b = ins.brilho[n]
        val x = t.left + i * pl.branca
        drawRoundRect(Brush.verticalGradient(listOf(lerp(Color(0xFFCFCBC1), acento, b), lerp(Color(0xFFF8F5EE), lerp(acento, Color.White, 0.3f), b)), t.top, t.bottom),
            Offset(x + 0.6f * s, t.top), Size(pl.branca - 1.2f * s, t.height - 2 * s), CornerRadius(4 * s))
        if (acesa(n)) drawRoundRect(acento, Offset(x + pl.branca * 0.3f, t.top + t.height * 0.72f), Size(pl.branca * 0.4f, 4 * s), CornerRadius(2 * s))
        if (i % 7 == 0) escrever(medidor, "Dó ${n / 12 + 3}", rotulo, Rect(x, t.top + t.height * 0.75f, x + pl.branca, t.bottom - 6 * s), Color(0x99101012), emBaixo = true)
    }
    for (i in 0 until 21) if (pl.temPreta(i)) {
        val n = pl.notaBranca(i) + 1
        val b = ins.brilho[n]
        val largura = pl.branca * 0.62f
        val x = t.left + (i + 1) * pl.branca - largura / 2
        drawRoundRect(Color(0xFF09090B), Offset(x - 1.5f * s, t.top), Size(largura + 3 * s, pl.alturaPreta + 3 * s), CornerRadius(4 * s))
        drawRoundRect(Brush.verticalGradient(listOf(lerp(Color(0xFF17171B), acento, b), lerp(Color(0xFF3B3C43), acento, b)), t.top, t.top + pl.alturaPreta),
            Offset(x, t.top), Size(largura, pl.alturaPreta), CornerRadius(3.5f * s))
        if (acesa(n)) drawRoundRect(acento, Offset(x + largura * 0.25f, t.top + pl.alturaPreta * 0.85f), Size(largura * 0.5f, 4 * s), CornerRadius(2 * s))
    }
}

private fun DrawScope.desenharPad(r: Rect, i: Int, ins: Instrumento, maos: MaosLive, medidor: TextMeasurer, corpo: TextStyle, s: Float, acento: Color) {
    val live = ins.live
    val apertado = maos.pads ushr i and 1 == 1
    val raio = 9 * s
    var cor = Color.White
    var luz: Float // 0 a 1
    var contorno = Color(0x24FFFFFF)
    val dentro = r.deflate(5 * s)
    if (live.padsNoInstrumento) {
        val led = Color(0xFF000000.toInt() or ins.estado[7 + i])
        luz = maxOf(led.red, led.green, led.blue)
        if (luz > 0.04f) cor = Color(led.red / luz, led.green / luz, led.blue / luz) else luz = 0f
        luz = maxOf(luz * 0.85f, ins.brilhoPad[i])
    } else if (i < 8) {
        val temSom = (0 until 8).any { live.cenas.containsKey(i * 8 + it) }
        cor = Color(0xFFF1ECE0)
        luz = if (live.banco == i) 0.95f else if (temSom) 0.26f else 0.05f
        if (live.tocando / 8 == i && live.tocando >= 0) contorno = acento
    } else {
        val onde = live.banco * 8 + i - 8
        val c = live.cenas[onde]
        cor = c?.cor ?: Color.White
        luz = when {
            c == null -> 0.03f
            !c.disponivel -> 0.08f
            live.tocando == onde -> 0.88f + 0.12f * ins.nivel
            else -> 0.42f
        }
        if (live.tocando == onde) contorno = Color.White
    }
    if (apertado) luz = minOf(1f, luz + 0.25f)
    caixa(r, Color(0xFF111114), raio)
    if (luz > 0.3f) caixa(r.inflate(3 * s), cor.copy(alpha = 0.22f * luz), raio + 3 * s)
    val claro = lerp(BORRACHA, lerp(cor, Color.White, 0.18f * luz), luz)
    val escuro = lerp(Color(0xFF121215), lerp(cor, Color.Black, 0.25f), luz)
    caixa(r, Brush.radialGradient(listOf(claro, escuro), r.center - Offset(0f, r.height * 0.15f), r.maxDimension * 0.75f), raio)
    caixa(r.deflate(0.8f * s), contorno, raio, (if (contorno.alpha > 0.5f) 2.4f else 1f) * s)
    val tinta = if (claro.claridade() > 0.45f) Cores.fundo else Cores.texto
    fun letra(unidades: Float, minimo: Float, maximo: Float) = (unidades * s / density / fontScale).coerceIn(minimo, maximo).sp
    when {
        live.padsNoInstrumento -> escrever(medidor, "${i + 1}", corpo.copy(fontSize = letra(18f, 11f, 22f)), dentro, tinta)
        i < 8 -> {
            escrever(medidor, "Banco", corpo.copy(fontSize = letra(13f, 9f, 15f)), Rect(dentro.left, dentro.top, dentro.right, dentro.top + dentro.height * 0.34f), tinta.copy(alpha = 0.85f))
            escrever(medidor, "${i + 1}", corpo.copy(fontSize = letra(30f, 17f, 36f)), Rect(dentro.left, dentro.top + dentro.height * 0.3f, dentro.right, dentro.bottom), tinta)
        }
        else -> {
            val c = live.cenas[live.banco * 8 + i - 8]
            val topo = Rect(dentro.left, dentro.top, dentro.right, dentro.top + 15 * s)
            escrever(medidor, "${i - 7}", corpo.copy(fontSize = letra(12f, 8.5f, 14f)), topo, tinta.copy(alpha = if (c == null) 0.45f else 0.85f))
            if (c != null) escrever(medidor, if (c.disponivel) c.nome else "${c.nome} (ausente)", corpo.copy(fontSize = letra(14.5f, 9.5f, 17f)),
                Rect(dentro.left - 2 * s, topo.bottom, dentro.right + 2 * s, dentro.bottom), tinta.copy(alpha = if (c.disponivel) 1f else 0.6f), 3)
        }
    }
}

// ---------------------------------------------------------------- guardar e organizar

/** Os oito bancos e as oito opções de um deles. `escolhida` = banco * 8 + opção, ou -1. */
@Composable
private fun Grade(ins: Instrumento, banco: Int, escolhida: Int, mudarBanco: (Int) -> Unit, escolher: (Int) -> Unit) {
    val live = ins.live
    Texto("Banco", tamanho = 14.sp, cor = Cores.suave)
    Row(Modifier.fillMaxWidth().padding(top = 6.dp, bottom = 14.dp), Arrangement.spacedBy(5.dp)) {
        for (b in 0 until 8) {
            val quantos = (0 until 8).count { live.cenas.containsKey(b * 8 + it) }
            Box(Modifier.weight(1f).height(52.dp).tocavel("Banco ${b + 1}, $quantos de 8 ocupadas") { mudarBanco(b) }.clip(RoundedCornerShape(12.dp))
                .background(if (b == banco) Cores.texto else if (quantos > 0) Cores.vidroForte else Cores.vidro), Alignment.Center) {
                Titulo("${b + 1}", 20.sp, cor = if (b == banco) Cores.fundo else Cores.texto)
            }
        }
    }
    Texto("Opção", tamanho = 14.sp, cor = Cores.suave)
    BoxWithConstraints(Modifier.padding(top = 6.dp)) {
        val colunas = if (maxWidth < 560.dp) 4 else 8
        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            for (l in 0 until 8 / colunas) Row(Modifier.fillMaxWidth(), Arrangement.spacedBy(6.dp)) {
                for (c in 0 until colunas) {
                    val onde = banco * 8 + l * colunas + c
                    val cena = live.cenas[onde]
                    val forma = RoundedCornerShape(14.dp)
                    val escura = cena == null || lerp(Cores.folha, cena.cor, 0.75f).claridade() < 0.45f
                    Column(Modifier.weight(1f).height(86.dp).tocavel("Opção ${onde % 8 + 1}: ${cena?.nome ?: "vazia"}") { escolher(onde) }.clip(forma)
                        .background(cena?.let { lerp(Cores.folha, it.cor, 0.75f) } ?: Cores.vidro)
                        .border(if (onde == escolhida) 3.dp else 0.dp, if (onde == escolhida) Color.White else Color.Transparent, forma).padding(8.dp, 7.dp)) {
                        Texto("${onde % 8 + 1}", tamanho = 13.sp, cor = if (escura) Cores.suave else Cores.fundo)
                        Texto(cena?.nome ?: "Vazia", tamanho = 13.sp, cor = if (cena == null) Cores.suave else if (escura) Cores.texto else Cores.fundo, peso = FontWeight.SemiBold, linhas = 3)
                    }
                }
            }
        }
    }
}

@Composable
private fun CampoNome(nome: String, dica: String, pronto: () -> Unit = {}, mudar: (String) -> Unit) {
    val teclado = LocalSoftwareKeyboardController.current
    Box(Modifier.fillMaxWidth().clip(CircleShape).background(Cores.vidro).padding(18.dp, 14.dp)) {
        if (nome.isEmpty()) Texto(dica, cor = Cores.suave, tamanho = 16.sp, linhas = 1)
        BasicTextField(nome, { mudar(it.take(40)) }, Modifier.fillMaxWidth().semantics { contentDescription = "Nome do som" }, singleLine = true,
            keyboardOptions = KeyboardOptions(KeyboardCapitalization.Sentences, imeAction = ImeAction.Done),
            keyboardActions = KeyboardActions(onDone = { pronto(); teclado?.hide() }), cursorBrush = SolidColor(Cores.texto),
            textStyle = TextStyle(Cores.texto, 16.sp, FontWeight.Medium, fontFamily = LocalLetras.current.corpo))
    }
}

@Composable
fun EnviarParaOLive(ins: Instrumento, aberta: Boolean, fechar: () -> Unit) {
    var onde by remember { mutableIntStateOf(0) }
    var nome by remember { mutableStateOf("") }
    val sugestao = ins.som?.nome ?: ins.mundo.nome
    LaunchedEffect(aberta) {
        if (!aberta) return@LaunchedEffect
        ins.relerLive()
        nome = ""
        // a primeira vaga a partir do último banco usado
        val banco = onde / 8
        onde = (0 until 64).map { (banco * 8 + it) % 64 }.firstOrNull { it !in ins.live.cenas } ?: onde
    }
    Folha(aberta, "Enviar para o Live", fechar, 0.94f) {
        Column(Modifier.fillMaxSize().imePadding().verticalScroll(rememberScrollState()).padding(18.dp, 2.dp, 18.dp, 26.dp)) {
            CampoNome(nome, sugestao) { nome = it }
            Box(Modifier.height(16.dp))
            Grade(ins, onde / 8, onde, { onde = it * 8 + onde % 8 }, { onde = it })
            Box(Modifier.height(18.dp))
            val ocupada = ins.live.cenas[onde]
            Pilula(if (ocupada != null) "Substituir “${ocupada.nome.take(22)}”" else "Guardar no banco ${onde / 8 + 1}, opção ${onde % 8 + 1}", true, ins.cor, Modifier.fillMaxWidth()) {
                if (ins.guardarNoLive(onde, nome.ifBlank { sugestao }, ocupada != null)) fechar()
            }
            Texto("Guarda o som como está agora, com tudo o que você mexeu. O instrumento não muda.", Modifier.padding(top = 10.dp), 14.sp, Cores.suave, FontWeight.Normal)
        }
    }
}

@Composable
private fun Organizar(ins: Instrumento, aberta: Boolean, fechar: () -> Unit) {
    var onde by remember { mutableIntStateOf(-1) }
    var banco by remember { mutableIntStateOf(0) }
    var movendo by remember { mutableStateOf(false) }
    var apagando by remember { mutableStateOf(false) }
    var nome by remember { mutableStateOf("") }
    LaunchedEffect(aberta) { if (aberta) { banco = ins.live.banco; onde = -1; movendo = false; apagando = false } }
    Folha(aberta, "Organizar o Live", fechar, 0.96f) {
        Column(Modifier.fillMaxSize().imePadding().verticalScroll(rememberScrollState()).padding(18.dp, 2.dp, 18.dp, 26.dp)) {
            Grade(ins, banco, onde, { banco = it; if (!movendo) onde = -1 }) { novo ->
                if (movendo) { ins.mudarLive(Motor.liveMover(onde, novo)); movendo = false }
                onde = novo
                apagando = false
                nome = ins.live.cenas[novo]?.nome.orEmpty()
            }
            Box(Modifier.height(14.dp))
            val cena = ins.live.cenas[onde]
            if (movendo) Texto("Escolha o novo lugar de “${cena?.nome}”. Se estiver ocupado, os dois trocam de lugar.", cor = Cores.suave)
            else if (cena == null) Texto("Toque em um som para mudar o nome, o lugar ou apagar.", cor = Cores.suave)
            else {
                val salvar = { if (nome.isNotBlank() && nome != cena.nome) ins.mudarLive(Motor.liveRenomear(onde, nome)) }
                CampoNome(nome, cena.nome, salvar) { nome = it }
                Row(Modifier.padding(top = 12.dp), Arrangement.spacedBy(8.dp)) {
                    Pilula("Salvar nome", nome.isNotBlank() && nome != cena.nome, Cores.texto) { salvar() }
                    Pilula("Mover", false, Cores.texto) { movendo = true }
                    Pilula(if (apagando) "Apagar mesmo" else "Apagar", apagando, Color(0xFFFF7A7E)) {
                        if (apagando) { ins.mudarLive(Motor.liveApagar(onde)); onde = -1 }
                        apagando = !apagando
                    }
                }
            }
        }
    }
}
