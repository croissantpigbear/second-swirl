"""The SD board slides in from the open back along its rails: does anything else in the shell stand in its way?"""
import sys, importlib
u = importlib.import_module(sys.argv[1]); s = u.make_shell()
g = u.ghost_parts()
board = g["sd_board"] + g["sd_socket"] + g["sd_joints"]
worst = max((board.translate([0, d, 0]) ^ s).volume() for d in [x * 0.5 for x in range(0, 80)])
print("SD board sliding in: hits shell %.2f" % worst)
