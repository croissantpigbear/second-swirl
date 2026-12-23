"""The oled receiver case: python3 oled.py <out dir>. The model itself is receiver_case.py."""
import os
VARIANT = "oled"
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "receiver_case.py")).read())
