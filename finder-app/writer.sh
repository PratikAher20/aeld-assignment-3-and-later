#!/bin/bash

writefile=$1
writestr=$2

if [ "$#" -ne 2 ]; then
    echo "Number of Arguments does not match"
    exit 1
fi

mkdir -p "$(dirname "$writefile")"
# echo "$(dirname "$writefile")"

if  ! echo ${writestr} > ${writefile};
then
  echo "Could not create file"
  exit 1
fi

exit