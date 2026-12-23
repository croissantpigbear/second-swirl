"""The noscreen receiver case: python3 noscreen.py <out dir>. The model itself is receiver_case.py."""
import os
VARIANT = "noscreen"
exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "receiver_case.py")).read())
