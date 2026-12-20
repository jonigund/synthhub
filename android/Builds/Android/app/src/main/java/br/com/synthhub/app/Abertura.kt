package br.com.synthhub.app

import android.animation.ValueAnimator
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.ClipOp
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.sp
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.pow

// A mesma abertura do computador (src/ui/IntroAnimation.cpp): as quatro ondas do ícone cruzam a tela, fecham-se na
// Esfera de Sinais e ela se abre como uma íris, mostrando o app, que já está pronto e tocando por baixo.

private const val ABRE = 2.2f
private const val FIM = 2.85f
private val FAIXAS = listOf(Color(0xFF4FE3FF), Color(0xFF7FA8FF), Color(0xFFA98BFF), Color(0xFFFF5FA2), Color(0xFFFFB454))
private val NOITE = Color(0xFF0B0A10)
private val POENTE = Color(0xFF1B1730)
private val FASES = floatArrayOf(245.5f, 245f, 309f, 172f) // onde cada onda do ícone começa, no quadro de 1024
private var jaAbriu = false // uma vez por processo: voltar ao app não repete a abertura

private fun onda(i: Int, periodos: Float): Float {
    val x = periodos - floor(periodos)
    return when (i) {
        0 -> -cos(2 * PI.toFloat() * x)
        1 -> if (x < 0.5f) -1 + 4 * x else 3 - 4 * x
        2 -> if (x < 0.1404f) -1 + 2 * x / 0.1404f else 1 - 2 * (x - 0.1404f) / 0.8596f
        else -> when {
            x < 0.4096f -> -1f
            x < 0.5f -> -1 + 2 * (x - 0.4096f) / 0.0904f
            x < 0.9096f -> 1f
            else -> 1 - 2 * (x - 0.9096f) / 0.0904f
        }
    }
}

private fun trecho(t: Float, de: Float, dura: Float) = ((t - de) / dura).coerceIn(0f, 1f)
private fun solta(x: Float) = 1 - (1 - x).pow(3)
private fun suave(x: Float) = x * x * (3 - 2 * x)
private fun passa(x: Float): Float { val y = x - 1; return 1 + 2.4f * y * y * y + 1.4f * y * y }
private fun entre(a: Float, b: Float, x: Float) = a + (b - a) * x

@Composable
fun Abertura() {
    // Quem desliga as animações do sistema entra direto.
    var viva by remember { mutableStateOf(!jaAbriu && ValueAnimator.areAnimatorsEnabled()) }
    if (!viva) { jaAbriu = true; return }
    var t by remember { mutableFloatStateOf(0f) }
    LaunchedEffect(Unit) {
        var antes = 0L
        while (t < FIM) withFrameNanos { agora ->
            if (antes != 0L) t += ((agora - antes) / 1e9f).coerceIn(0f, 1f / 25f) // um engasgo atrasa, não corta
            antes = agora
        }
        jaAbriu = true
        viva = false
    }
    val medidor = rememberTextMeasurer(16)
    val letras = LocalLetras.current
    val caminho = remember { Path() }
    val disco = remember { Path() }
    Canvas(Modifier.fillMaxSize()
        .semantics { contentDescription = "Abertura do Synth Hub. Toque para pular." }
        .pointerInput(Unit) { awaitEachGesture { awaitFirstDown().consume(); if (t < ABRE) t = ABRE } }) {
        val l = size.width; val a = size.height; val menor = min(l, a)
        val c = Offset(l / 2, a * 0.44f)
        val raio = menor * if (a > l) 0.25f else 0.19f
        val unidade = raio / 356f
        val abrindo = trecho(t, ABRE, FIM - ABRE)
        val furo = if (abrindo > 0f) hypot(l, a) * 0.75f * abrindo.pow(2.2f) else 0f
        val junta = suave(trecho(t, 0.6f, 0.7f))
        val corre = 5 * (1 - solta(trecho(t, 0f, 2.1f)))
        val ex = unidade * entre(2.1f, 1f, junta); val ey = unidade * entre(2.3f, 1f, junta)

        fun traca(i: Int, de: Float, ate: Float, passo: Float): Offset {
            val repouso = 142.4f * (i - 1.5f) * ey + c.y
            fun y(x: Float) = repouso + 34 * ey * onda(i, ((x - c.x) / ex + 512 - FASES[i]) / 356f + corre)
            caminho.rewind()
            caminho.moveTo(de, y(de))
            var x = de + passo
            while (x < ate) { caminho.lineTo(x, y(x)); x += passo }
            caminho.lineTo(ate, y(ate))
            return Offset(ate, y(ate))
        }

        disco.rewind(); disco.addOval(Rect(c, furo))
        clipPath(disco, ClipOp.Difference) {
            drawRect(Brush.radialGradient(listOf(POENTE, NOITE), c, maxOf(l, a) * 0.6f))
            val livre = 1 - suave(trecho(t, 0.85f, 0.45f))
            if (livre > 0f) for (i in 0..3) {
                val cabeca = l * suave(trecho(t, 0.06f * i, 0.7f))
                if (cabeca <= 1f) continue
                val ponta = traca(i, 0f, cabeca, 3f)
                for ((grossura, forca) in listOf(0.034f to 0.07f, 0.018f to 0.13f, 0.0075f to 1f))
                    drawPath(caminho, FAIXAS[i], forca * livre, Stroke(menor * grossura, cap = StrokeCap.Round, join = StrokeJoin.Round))
                if (cabeca < l) {
                    drawCircle(Color.White, menor * 0.025f, ponta, 0.18f)
                    drawCircle(Color.White, menor * 0.01f, ponta, 0.95f)
                }
            }
            val pulso = trecho(t, 1.2f, 0.8f)
            if (pulso > 0f && pulso < 1f)
                drawCircle(FAIXAS[2], raio * entre(1f, 2.9f, solta(pulso)), c, 0.45f * (1 - pulso), Stroke(raio * 0.05f * (1 - pulso)))
            val cresce = trecho(t, 0.8f, 0.55f)
            if (cresce > 0f) {
                val r = (raio * passa(cresce)).coerceAtLeast(0f) * (1 + 0.12f * abrindo)
                disco.rewind(); disco.addOval(Rect(c, r))
                clipPath(disco) {
                    drawCircle(FAIXAS[0], r, c)
                    for (i in 0..3) {
                        traca(i, c.x - r - 4, c.x + r + 4, 2f)
                        caminho.lineTo(c.x + r + 4, c.y + r + 4); caminho.lineTo(c.x - r - 4, c.y + r + 4); caminho.close()
                        drawPath(caminho, FAIXAS[i + 1])
                    }
                    for (i in 0..3) {
                        traca(i, c.x - r - 4, c.x + r + 4, 2f)
                        drawPath(caminho, Color(0xFF151222), style = Stroke(26 * ey, join = StrokeJoin.Round))
                    }
                }
            }
            // O nome, letra por letra, cada uma nascendo na cor de uma faixa.
            val estilo = TextStyle(fontFamily = letras.titulo, fontWeight = FontWeight.Bold, fontSize = (raio * 0.38f / density / fontScale).sp)
            val vao = raio * 0.07f
            val medidas = "SYNTH HUB".map { if (it == ' ') null else medidor.measure(it.toString(), estilo) }
            val larguras = medidas.map { it?.size?.width?.toFloat() ?: (raio * 0.16f) }
            var x = c.x - (larguras.sum() + vao * (larguras.size - 1)) / 2
            val some = 1 - trecho(t, ABRE, 0.25f)
            medidas.forEachIndexed { i, m ->
                val entra = solta(trecho(t, 1.2f + 0.045f * i, 0.4f))
                if (m != null && entra > 0f) withTransform({ translate(x, c.y + raio * 1.42f + (1 - entra) * raio * 0.35f) }) {
                    drawText(m, lerp(FAIXAS[i % 5], Color(0xFFF2EFF8), entra * entra), alpha = entra * some)
                }
                x += larguras[i] + vao
            }
            if (abrindo > 0f) for (i in 4 downTo 0)
                drawCircle(FAIXAS[i], furo + raio * (0.224f + 0.25f * abrindo) * (i + 1), c, min(1f, abrindo * 8))
        }
    }
}
