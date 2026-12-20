package br.com.synthhub.app

import java.nio.ByteBuffer

/** Ponte com o motor em C++ (android/nativo/Ponte.cpp). Chamar sempre na thread principal, salvo onde indicado. */
object Motor {
    const val TECLA = 0
    const val PAD = 1
    const val KNOB = 2
    const val FADER = 3
    const val BOTAO = 4
    const val PITCH = 5
    const val MOD = 6

    external fun iniciar()
    external fun ligarAudio(): Boolean
    external fun desligarAudio()
    external fun quadro(pixels: ByteBuffer, estado: IntArray, luz: IntArray): Boolean
    external fun repetirQuadro()
    external fun controle(tipo: Int, indice: Int, valor: Float)
    external fun girar(knob: Int, passos: Int)
    external fun firmwares(): String
    external fun firmwareAtivo(): String
    external fun trocarFirmware(id: String): String
    external fun sons(): String
    external fun escolherSom(i: Int)
    external fun empilharSom(i: Int)
    external fun audio(): String
    external fun escolherSaida(nome: String): Boolean
    external fun escolherBuffer(amostras: Int): Boolean
    external fun controladores(): String
    external fun usarControlador(id: String)
    external fun curva(): Int
    external fun escolherCurva(i: Int)
    external fun comecarCalibracao()
    external fun notasDaCalibracao(): Int
    external fun terminarCalibracao(): Boolean
    external fun aprender(tipo: Int, indice: Int): Boolean
    external fun cancelarAprender()
    external fun mensagemAprender(): String
    external fun mapeamentos(): Int
    external fun limparMapeamentos(): Int
    external fun bibliotecas(): String

    /** Valida e copia o arquivo: chamar fora da thread principal. */
    external fun adicionarBiblioteca(caminho: String): String
    external fun abrirBiblioteca(caminho: String)
    external fun removerBiblioteca(caminho: String): String

    // Modo Live. `onde` = banco * 8 + opção, contados de zero; texto devolvido = erro, ou vazio.
    external fun live(): String
    external fun liveAtivar(ligado: Boolean)
    external fun livePads(noInstrumento: Boolean)
    external fun liveControle(tipo: Int, indice: Int, valor: Float, relativo: Boolean)
    external fun liveGuardar(onde: Int, nome: String, substituir: Boolean): String
    external fun liveRenomear(onde: Int, nome: String): String
    external fun liveApagar(onde: Int): String
    external fun liveMover(de: Int, para: Int): String
}
