package br.com.synthhub.app

val NOTAS = listOf("Dó", "Dó♯", "Ré", "Mi♭", "Mi", "Fá", "Fá♯", "Sol", "Lá♭", "Lá", "Si♭", "Si")
private val SUSTENIDOS = listOf("C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B")
private val BEMOIS = listOf("C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B")
private val NOTAS_SUSTENIDO = listOf("Dó", "Dó♯", "Ré", "Ré♯", "Mi", "Fá", "Fá♯", "Sol", "Sol♯", "Lá", "Lá♯", "Si")
private val NOTAS_BEMOL = listOf("Dó", "Ré♭", "Ré", "Mi♭", "Mi", "Fá", "Sol♭", "Sol", "Lá♭", "Lá", "Si♭", "Si")

/** Grafia pelo tom: Si♭ menor tem Ré♭, não Dó♯. `volta` de cada escala leva ao tom maior com a mesma armadura. */
private fun usaBemol(tom: Int, escala: Escala): Boolean {
    val maior = (tom + escala.volta) % 12
    return maior in setOf(5, 10, 3, 8) || (maior == 1 && tom != 1 && tom != 6)
}
fun nomeNoTom(nota: Int, tom: Int, escala: Escala) = (if (usaBemol(tom, escala)) NOTAS_BEMOL else NOTAS_SUSTENIDO)[nota % 12]

const val PRIMEIRA = 48 // C3: primeira das 37 teclas do motor
const val ULTIMA = 84

class Escala(val nome: String, val graus: IntArray, val acordes: IntArray, val volta: Int)

private val MAIOR = intArrayOf(0, 2, 4, 5, 7, 9, 11)
private val MENOR = intArrayOf(0, 2, 3, 5, 7, 8, 10)
val ESCALAS = listOf(
    Escala("Maior", MAIOR, MAIOR, 0),
    Escala("Menor", MENOR, MENOR, 3),
    Escala("Pentatônica maior", intArrayOf(0, 2, 4, 7, 9), MAIOR, 0),
    Escala("Pentatônica menor", intArrayOf(0, 3, 5, 7, 10), MENOR, 3),
    Escala("Blues", intArrayOf(0, 3, 5, 6, 7, 10), MENOR, 3),
    Escala("Dórica", intArrayOf(0, 2, 3, 5, 7, 9, 10), intArrayOf(0, 2, 3, 5, 7, 9, 10), 10),
    Escala("Mixolídia", intArrayOf(0, 2, 4, 5, 7, 9, 10), intArrayOf(0, 2, 4, 5, 7, 9, 10), 5),
    Escala("Menor harmônica", intArrayOf(0, 2, 3, 5, 7, 8, 11), intArrayOf(0, 2, 3, 5, 7, 8, 11), 3),
)

class Acorde(val cifra: String, val grau: String, val notas: IntArray)

private val ROMANOS = listOf("I", "II", "III", "IV", "V", "VI", "VII")

/** Os sete acordes do tom, em posições próximas (para emendar sem saltos) e com o baixo embaixo. */
fun acordesDoTom(tom: Int, escala: Escala, setima: Boolean): List<Acorde> = List(7) { g ->
    val e = escala.acordes
    fun grau(n: Int) = e[n % 7] + 12 * (n / 7)
    val raiz = grau(g)
    val alturas = (if (setima) listOf(0, 2, 4, 6) else listOf(0, 2, 4)).map { grau(g + it) - raiz }
    val terca = alturas[1]; val quinta = alturas[2]
    val base = when {
        quinta == 6 -> if (setima && alturas[3] == 10) "m7(♭5)" else "°"
        quinta == 8 -> "aum"
        terca == 3 -> "m"
        else -> ""
    }
    val extra = if (!setima || quinta == 6) "" else if (alturas[3] == 11) "7M" else "7"
    val r = (tom + raiz) % 12
    val notas = sortedSetOf(PRIMEIRA + r)
    for (a in alturas) notas += 60 + (r + a) % 12
    val romano = ROMANOS[g].let { if (terca == 3) it.lowercase() else it } + if (quinta == 6) "°" else ""
    Acorde((if (usaBemol(tom, escala)) BEMOIS else SUSTENIDOS)[r] + base + extra, romano, notas.toIntArray())
}
