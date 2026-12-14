# Draws the Second Swirl logo (48x32) with Pillow: prints it, and writes bits.txt (one row of 0/1 per line, upright).
# src/dw_vmu_static_data.c holds the same image turned 180 degrees (the console order a VMU expects).
import math
from PIL import Image, ImageDraw
W,H,K=48,32,8
im=Image.new('L',(W*K,H*K),0); d=ImageDraw.Draw(im)
cx,cy=24*K,11.5*K
pts=[]
turns=2.25; a=1.0*K; b=4.6*K/(2*math.pi)
for i in range(0,600):
    t=i/600*turns*2*math.pi
    r=a+b*t
    pts.append((cx+r*math.cos(t), cy+r*math.sin(t)*0.95))
d.line(pts,fill=255,width=int(2.2*K),joint='curve')
sm=im.resize((W,H),Image.BOX)
bits=[[1 if sm.getpixel((x,y))>110 else 0 for x in range(W)] for y in range(H)]
for y in range(24,32):
    for x in range(W): bits[y][x]=0
F={'S':["111","100","111","001","111"],'E':["111","100","110","100","111"],'C':["111","100","100","100","111"],
   'O':["111","101","101","101","111"],'N':["110","101","101","101","101"],'D':["110","101","101","101","110"],
   'W':["101","101","101","111","101"],'I':["111","010","010","010","111"],'R':["110","101","110","101","101"],'L':["100","100","100","100","111"],' ':["000"]*5}
txt="SECOND SWIRL"; x=1
for ch in txt:
    g=F[ch]
    for yy in range(5):
        for xx in range(3):
            if g[yy][xx]=='1': bits[26+yy][x+xx]=1
    x+=4
for row in bits: print(''.join('#' if v else '.' for v in row))
open('bits.txt','w').write('\n'.join(''.join(map(str,r)) for r in bits))
