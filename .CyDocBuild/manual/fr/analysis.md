---
id: analysis
title: Analyser et comparer des fichiers
description: Examiner des plages, interpréter des signatures et reconstruire des fragments.
section: Guide
parent: overview
order: 10
sourceRevision: 1
---

## Inspecter les octets {#hex}

Dans **Hex**, sélectionnez les octets à examiner. L’inspecteur de valeurs interprète la sélection comme des entiers, des flottants ou du texte. Choisissez l’ordre des octets adapté aux valeurs sur plusieurs octets. Cherchez une signature comme `50 4B ?? ?4`. Le joker `??` accepte tout octet. Un demi-octet peut aussi être un joker, comme dans `?4` ou `4?`.

Consignez la source et l’offset lorsque vous signalez une correspondance. Un offset dans une sous-plage est compté depuis le début de celle-ci. Les annotations associent les champs d’une structure détectée aux plages d’octets correspondantes.

## Identifier et comparer {#identify}

Utilisez **Triage** pour examiner les signatures de format, l’entropie et les chaînes ASCII lisibles. Confirmez un résultat dans **Artefacts** avant de traiter sa plage d’octets comme un fichier récupéré. Une entropie élevée peut provenir de la compression ou du chiffrement. Recoupez-la avec les indices de format et de structure.

Avec deux sources ouvertes, utilisez **Comparaison** pour comparer leurs plages. Le diff décrit les remplacements, les insertions et les suppressions. Tenez compte des offsets dans les deux sources lorsque vous signalez une différence.

## Reconstruire et inspecter {#recover}

Pour reconstruire des fragments, choisissez **Analyse → Carving fragmenté**. Renseignez l’offset de départ, la zone de recherche et la taille des blocs de manière à placer un en-tête de fichier pris en charge dans le premier bloc. Vérifiez dans **Artefacts** les plages source retrouvées et leur ordre.

Utilisez **Analyse → Statistiques par plan de bits** pour examiner un canal et un plan de bits d’une image ou d’un fichier WAV pris en charge. Comparez les mesures atypiques à une référence adaptée. Les builds avec LIEF répertorient les sections, imports et symboles PE, ELF et Mach-O. Avec LIEF et Capstone, ils affichent aussi les instructions décodées, leurs offsets et leurs adresses virtuelles.
