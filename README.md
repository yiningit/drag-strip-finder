# Drag Strip Finder

Street drag racing requires finding roads that satisfy certain criteria. 

The road must be:
- Straight enough, for a long enough distance, with least slope desired,
- Experience little traffic (or at least have predictable periods of low traffic),
- Be far from residentials, to prevent noise complaints leading to interruption,
- Etc.

The program will allow a user to upload a city's street map as an OSM file, and identifies candidate drag strips based on the above criteria.

## Progress

**Currently:** OSM Parser, extracts Node and Way tags into struct object.

**Upcoming:** Integrate road curvature scoring -> progress towards visual representation of graph.

## Notes and Acknowledgements

This project was used to learn C in preparation for USYD's COMP2017, and as an exercise in graph-based search problems. 

This project was inspired by [a Youtube video on the history of NYC street racing](https://youtu.be/KSBj4ENbQTA).