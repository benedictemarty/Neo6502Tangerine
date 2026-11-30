#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Décode un enregistrement de cassette XBUG (WAV PCM 8/16 bits) en fichier .TAP (format de Geoff MacDonald).

    tools/wav2tap.py ENTREE.wav SORTIE.tap [--clock HZ]

Sans --clock, l'horloge est essayée à 750 000 Hz (enregistrements de mt_host et de la carte) puis à 1 500 000 Hz
(cassettes d'époque : tonalités d'environ 2 300 et 1 200 Hz). Le décodage commence à la première amorce
(tonalité haute continue), les parasites qui la précèdent sont ignorés.

Signal (docs/CASSETTE.md, décodé d'XBUG) : périodes complètes mesurées d'un front montant au suivant, comme
XBUG ($F53D) : courte (≤ 780 cycles à 750 kHz) = tonalité haute, longue = basse. CUTS : bit 1 = 8 périodes
hautes, bit 0 = 4 basses ; rapide : une période par bit. Octet : 0, 8 bits (poids faible d'abord), parité
impaire, 3 bits d'arrêt à 1. Fichier : amorce, nom (8), fin (fort, faible), début (fort, faible), données,
somme de contrôle (somme des données modulo 256) répétée 16 fois.
"""
import struct
import sys


def read_wav(path):
    d = open(path, 'rb').read()
    if d[:4] != b'RIFF' or d[8:12] != b'WAVE':
        sys.exit('wav2tap : pas un fichier WAV')
    off, rate, ch, bits, data = 12, 0, 0, 0, None
    while off + 8 <= len(d):
        cid, n = d[off:off + 4], struct.unpack('<I', d[off + 4:off + 8])[0]
        body = d[off + 8:off + 8 + n]
        if cid == b'fmt ':
            fmt, ch, rate = struct.unpack('<HHI', body[:8])
            bits = struct.unpack('<H', body[14:16])[0]
            if fmt != 1 or bits not in (8, 16):
                sys.exit('wav2tap : WAV PCM 8 ou 16 bits attendu')
        elif cid == b'data':
            data = body
        off += 8 + n + (n & 1)
    if data is None or not rate:
        sys.exit('wav2tap : données absentes')
    frame = ch * bits // 8
    if bits == 8:
        s = [data[i] - 128 for i in range(0, len(data) - frame + 1, frame)]
    else:
        s = [struct.unpack_from('<h', data, i)[0] for i in range(0, len(data) - frame + 1, frame)]
    return rate, s


def periods(rate, s, clock):
    """Longueurs (en cycles d'horloge) des périodes complètes, d'un front montant au suivant."""
    hi = max(s) * 0.07
    lo = min(s) * 0.07
    level, last, out = s[0] > 0, None, []
    for i, x in enumerate(s):
        new = True if x > hi else False if x < lo else level
        if new and not level:                      # front montant (hystérésis, comme MAME)
            if last is not None:
                out.append((i - last) * clock / rate)
            last = i
        level = new
    return out


def bits_of(per, fast):
    hi = [p <= 780 for p in per]
    if fast:
        return [1 if h else 0 for h in hi]
    bits, i = [], 0
    while i < len(hi):                             # CUTS : séries de périodes de même tonalité
        j = i
        while j < len(hi) and hi[j] == hi[i]:
            j += 1
        n = j - i
        bits += [1] * round(n / 8) if hi[i] else [0] * round(n / 4)
        i = j
    return bits


def bytes_of(bits):
    out, i = [], 0
    while i < len(bits):
        if bits[i] == 1:
            i += 1
            continue
        if i + 10 > len(bits):
            break
        v = sum(bits[i + 1 + k] << k for k in range(8))
        if (bin(v).count('1') + bits[i + 9]) % 2 != 1:
            raise ValueError('parité fausse à l\'octet %d' % len(out))
        out.append(v)
        i += 10
    return out


LEADER = 200          # périodes hautes d'affilée : amorce (une cassette d'époque en compte près de 4 000)
CLOCKS = (750000, 1500000)


def from_leader(per):
    """Périodes à partir de la première amorce ; None s'il n'y en a pas d'assez longue."""
    n = 0
    for i, p in enumerate(per):
        n = n + 1 if p <= 780 else 0
        if n == LEADER:
            return per[i - LEADER + 1:]
    return None


def decode_periods(per):
    """(fichier, None) si les périodes contiennent un fichier XBUG intègre, sinon (None, dernière erreur)."""
    last_err = None
    for fast in (False, True):
        try:
            b = bytes_of(bits_of(per, fast))
        except ValueError as e:
            last_err = e
            continue
        if len(b) < 12 + 16:
            continue
        end, start = b[8] << 8 | b[9], b[10] << 8 | b[11]
        n = end - start + 1
        if n <= 0 or len(b) < 12 + n + 16:
            continue
        data = b[12:12 + n]
        if any(c != sum(data) & 0xFF for c in b[12 + n:12 + n + 16]):
            last_err = ValueError('somme de contrôle fausse')
            continue
        return (bytes(b[:8]), end, start, bytes(data), 'rapide' if fast else 'CUTS'), None
    return None, last_err


def decode(path, clock=None):
    rate, s = read_wav(path)
    last_err = None
    for hz in (clock,) if clock else CLOCKS:
        per = periods(rate, s, hz)
        for part in (from_leader(per), per):
            if part is None:
                continue
            found, err = decode_periods(part)
            if found:
                return found + (hz,)
            last_err = err or last_err
    sys.exit('wav2tap : aucun fichier XBUG lisible (%s)' % (last_err or 'signal non reconnu'))


def main():
    args = sys.argv[1:]
    clock = None
    if '--clock' in args:
        k = args.index('--clock')
        clock = int(args[k + 1])
        del args[k:k + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    name, end, start, data, mode, hz = decode(args[0], clock)
    with open(args[1], 'wb') as f:
        f.write(name + bytes([end >> 8, end & 0xFF, start >> 8, start & 0xFF]) + data)
    print('%s : « %s » $%04X-$%04X (%d octets, %s, horloge %d Hz)' % (args[1], name.decode('ascii', 'replace'), start,
                                                                    end, len(data), mode, hz))


if __name__ == '__main__':
    main()
