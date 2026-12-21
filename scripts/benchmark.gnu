set terminal pngcairo size 1000,600 font ',11'
set output outfile
set datafile separator '\t'
set title 'ID generation: inserts per second'
set ylabel 'Inserts per second (mean of 3 runs)'
set xlabel 'Concurrent clients'
set style data histograms
set style histogram clustered gap 1
set style fill solid border -1
set boxwidth 0.8
set yrange [0:*]
set grid ytics
set key top left
plot for [col=2:4] datafile using col:xtic(1) title columnheader
