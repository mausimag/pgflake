set terminal pngcairo size 1100,650 font ',11'
set output outfile
set datafile separator '\t'
set title 'PostgreSQL table and primary key index size'
set ylabel 'Bytes per row (mean of 3 runs)'
set xlabel 'Generator and concurrent clients'
set style data histograms
set style histogram rowstacked
set style fill solid border -1
set boxwidth 0.7
set yrange [0:*]
set grid ytics
set key top right
set xtics rotate by -20
plot datafile using 2:xtic(1) title 'Table', '' using 3 title 'Primary key index'
