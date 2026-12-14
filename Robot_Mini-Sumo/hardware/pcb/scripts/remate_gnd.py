"""Remate tras autoroute.py: une al plano de GND los pads de GND que se quedan aislados.

Freerouting deja los pads de GND sin pista (los conecta el plano), pero a veces las pistas
dejan un pad encerrado. Para cada uno se prueba una vía de GND al lado del pad, unida con una
pista corta, y se queda la primera posición que pasa el DRC sin errores.
Uso: python3 scripts/remate_gnd.py   (después de autoroute.py)
"""
import os
import re
import tempfile

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.normpath(os.path.join(HERE, '..', 'robot_sumo.kicad_pcb'))


def drc(board):
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    rpt = tempfile.mktemp(suffix='.rpt')
    pcbnew.WriteDRCReport(board, rpt, pcbnew.EDA_UNITS_MILLIMETRES, True)
    txt = open(rpt).read()
    viol = int(re.search(r'Found (\d+) DRC violations', txt).group(1))
    pads = re.findall(r'PTH pad (\S+) \[GND\] of (\S+)', txt.split('unconnected pads')[1])
    return viol, pads


def main():
    board = pcbnew.LoadBoard(PCB)
    viol, pads = drc(board)
    while pads:
        num, ref = pads[0]
        pad = [p for p in board.FindFootprintByReference(ref).Pads() if p.GetNumber() == num][0]
        c = pad.GetPosition()
        hecho = False
        for d in (2.2, 3.0, 3.8):
            for dx, dy in ((0, d), (0, -d), (d, 0), (-d, 0), (d, d), (-d, d), (d, -d), (-d, -d)):
                for capa in (pcbnew.F_Cu, pcbnew.B_Cu):
                    v = pcbnew.PCB_VIA(board)
                    pos = pcbnew.VECTOR2I(c.x + pcbnew.FromMM(dx), c.y + pcbnew.FromMM(dy))
                    v.SetPosition(pos); v.SetWidth(pcbnew.FromMM(1.2)); v.SetDrill(pcbnew.FromMM(0.6))
                    v.SetNet(pad.GetNet())
                    t = pcbnew.PCB_TRACK(board)
                    t.SetStart(c); t.SetEnd(pos); t.SetWidth(pcbnew.FromMM(0.6)); t.SetLayer(capa)
                    t.SetNet(pad.GetNet())
                    board.Add(v); board.Add(t)
                    v2, p2 = drc(board)
                    if v2 == 0 and (num, ref) not in p2 and len(p2) < len(pads):
                        pads = p2
                        print(f'{ref}.{num}: vía de GND en ({pcbnew.ToMM(pos.x):.2f}, {pcbnew.ToMM(pos.y):.2f})')
                        hecho = True
                        break
                    board.Remove(t); board.Remove(v)
                if hecho:
                    break
            if hecho:
                break
        if not hecho:
            print(f'{ref}.{num}: sin solución automática')
            pads = pads[1:]
    pcbnew.SaveBoard(PCB, board)


if __name__ == '__main__':
    main()
