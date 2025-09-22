#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <iostream>


int main(int argc, char * argv[] )
{
    int i=0;

    setlinebuf(stdout);;
    setlinebuf(stderr);;

    while(1)
    {
	if( i%2 )
	    fprintf(stdout, "%d\n\r",i++);
	else
	    fprintf(stderr, "%d\n\r",i++);
	    
	usleep(100);
    
    }
    return 0;
}