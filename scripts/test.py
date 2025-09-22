#!/usr/bin/python

import time
import sys;


def stdout(str):
    sys.stdout.writelines(str + "\n" );
    
def stderr(str):
    sys.stderr.writelines(str + "\n" );


i = 0;

while(1):
    stderr( ("%d" % i ) )
    time.sleep(0.01)
    i = i + 1
