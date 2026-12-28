package com.toniaudio.djaaay

/**
 * Tutto quello che l'interfaccia chiede al motore audio passa da qui. In app è [PonteNativo];
 * nei test (logica e "foto" della schermata) un ponte finto, così non serve il motore C++.
 */
interface Ponte {
    fun comando(deck: Int, tipo: Int, a: Double = 0.0, b: Double = 0.0)
    fun impostaDeck(deck: Int, parametro: Int, valore: Float)
    /** Griglia delle battute del brano nel deck (per il SYNC continuo); periodo 0 = nessuna. */
    fun griglia(deck: Int, periodo: Double, primo: Double, battiti: DoubleArray?)
    fun impostaMixer(parametro: Int, canale: Int, valore: Float)
    fun impostaFx(deck: Int, parametro: Int, tipo: Int, valore: Float)
    fun campionatore(tipo: Int, pad: Int, valore: Int = 0)
    /** EDIT: il pad suona da `inizio` a `fine` secondi (fine 0 = fino alla fine). */
    fun taglioCampione(pad: Int, inizio: Float, fine: Float)
    fun tempoCampione(pad: Int, aTempo: Boolean, bpm: Float)  // A TEMPO: sulla battuta e ai BPM del deck
    fun impostaDvs(parametro: Int, valore: Float)
    /** 8 valori (vedi djaaay_jni.cpp) e poi lo scope: 256 punti (x, y), del giradischi 0 o 1. */
    fun statoDvs(dest: FloatArray, giradischi: Int)
    fun stato(dest: DoubleArray)
}

/** Codici dei comandi del deck: stesso ordine di ComandoDeck::Tipo in engine/Deck.h. */
object Cmd {
    const val PLAY = 1
    const val PLAY_PAUSA = 2
    const val CUE_GIU = 3
    const val CUE_SU = 4
    const val VAI = 5
    const val TOCCO_INIZIO = 6
    const val TOCCO_SPOSTA = 7
    const val TOCCO_FINE = 8
    const val IMPOSTA_CUE = 9
    const val LOOP = 10
    const val ALLINEA = 12  // ComandoDeck::Allinea (11 = Griglia, non dal ponte)
    const val HOT_CUE_GIU = 13  // a = secondi, b = numero: da fermo suona finché tenuto
    const val HOT_CUE_SU = 14   // b = numero
}

/** Parametri di impostaDeck. */
object ParDeck {
    const val PITCH = 0
    const val FRIZIONE = 1
    const val AVVIO = 2
    const val FRENATA = 3
    const val KEYLOCK = 4
    const val DVS = 5
    const val SINCRO = 6
    const val SLIP = 7
    const val AUTOGAIN = 8  // guadagno lineare del deck (1 = spento)
    const val SPINTA = 9    // pitch bend / jog: in più sul tempo del deck, anche col SYNC
}

/** Parametri di impostaDvs. */
object ParDvs {
    const val TIPO = 0
    const val GIRI45 = 1
    const val ASSOLUTA = 2
    const val SENSIBILITA = 3
    const val PROTEZIONE = 4
    const val GUADAGNO = 5
    const val CALIBRA = 6
    const val AZZERA = 7
    const val TIPO_B = 8    // tipo e giri del giradischi 2 (TIPO e GIRI45 = giradischi 1)
    const val GIRI45_B = 9
    const val INIZIO = 10   // punto 0 (secondi del disco) del giradischi 1 e del 2
    const val INIZIO_B = 11
    const val REGISTRA = 12  // REC del segnale timecode grezzo: v = giradischi, -1 = spento
    const val TEMPO_VINILE = 13  // 1 = il tempo lo dà il vinile, 0 = l'app (pitch del deck / SYNC)
}

/** Parametri di impostaMixer. */
object ParMixer {
    const val GAIN = 0
    const val ALTI = 1
    const val MEDI = 2
    const val BASSI = 3
    const val FILTRO = 4
    const val VOLUME = 5
    const val CUFFIA = 6
    const val CROSSFADER = 10
    const val CURVA = 11
    const val INVERTI = 12
    const val MASTER = 13
    const val MIX_CUFFIE = 14
    const val VOLUME_CUFFIE = 15
    const val ESTERNO = 16  // mixer esterno: deck A sulle uscite 1-2, deck B sulle 3-4
    const val CAMPIONATORE_SU_B = 17  // One Deck: campionatore sul canale B (altrimenti al master / canale in onda)
    const val VOLUME_CAMPIONATORE = 18
}

/** Comandi del campionatore. */
object CmdCampione {
    const val PREMI = 0
    const val LASCIA = 1
    const val TOGLI = 2
    const val MODO = 3
    const val FERMA = 4
}

/** Parametri di impostaFx (vedi djaaay_jni.cpp): i parametri "per tipo" valgono per l'effetto `tipo`. */
object ParFx {
    const val ACCESO = 0
    const val TIPO = 1
    const val DRY_WET = 2
    const val PARAM1 = 3
    const val PARAM2 = 4
    const val SCELTA = 5
    const val BATTITO = 6
    const val FILTRO = 7  // unico per tutti gli effetti: +Hz = da lì in su, −Hz = da lì in giù, 0 = spento
}

object PonteNativo : Ponte {
    override fun comando(deck: Int, tipo: Int, a: Double, b: Double) = Motore.comando(deck, tipo, a, b)
    override fun impostaDeck(deck: Int, parametro: Int, valore: Float) = Motore.impostaDeck(deck, parametro, valore)
    override fun griglia(deck: Int, periodo: Double, primo: Double, battiti: DoubleArray?) =
        Motore.grigliaDeck(deck, periodo, primo, battiti)
    override fun impostaMixer(parametro: Int, canale: Int, valore: Float) = Motore.impostaMixer(parametro, canale, valore)
    override fun impostaFx(deck: Int, parametro: Int, tipo: Int, valore: Float) = Motore.impostaFx(deck, parametro, tipo, valore)
    override fun campionatore(tipo: Int, pad: Int, valore: Int) = Motore.campionatore(tipo, pad, valore)
    override fun taglioCampione(pad: Int, inizio: Float, fine: Float) = Motore.taglioCampione(pad, inizio, fine)
    override fun tempoCampione(pad: Int, aTempo: Boolean, bpm: Float) = Motore.tempoCampione(pad, aTempo, bpm)
    override fun impostaDvs(parametro: Int, valore: Float) = Motore.impostaDvs(parametro, valore)
    override fun statoDvs(dest: FloatArray, giradischi: Int) = Motore.statoDvs(dest, giradischi)
    override fun stato(dest: DoubleArray) = Motore.stato(dest)
}
