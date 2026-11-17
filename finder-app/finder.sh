#!/bin/bash
num_files=0

if [ "$#" -eq 2 ]; then
  if [ "-d" $1 ]; then
    num_files=$(find $1 -type f | wc -l)
    match_lines=$(grep -r $2 $1 | wc -l)
    echo "The number of files are ${num_files} and the number of matching lines are ${match_lines}"    
  else
      echo "Directory does not exists"
      exit 1
  fi
else
 echo "Number of Arguments does not match"
 exit 1
fi	


