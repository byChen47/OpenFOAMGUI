#!/usr/bin/env bash
# Shared helpers for the OpenFOAM Workbench mock runtime (tests only).

OFWB_MOCK_ROOT="${OFWB_MOCK_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"

mock_banner() {
    local exe="$1"
    echo "/*---------------------------------------------------------------------------*\\"
    echo "  =========                 |"
    echo "  \\\\      /  F ield         | OpenFOAM: The Open Source CFD Toolbox"
    echo "   \\\\    /   O peration     | Website:  https://openfoam.com"
    echo "    \\\\  /    A nd           | Version:  v2606-mock"
    echo "     \\\\/     M anipulation  |"
    echo "\\*---------------------------------------------------------------------------*/"
    echo "Build  : OpenFOAM-v2606-mock (UI test shim - NOT a real CFD solver)"
    echo "Exec   : ${exe}"
    echo "Date   : $(date)"
    echo "Host   : $(hostname)"
    echo "PID    : $$"
    echo "Case   : $(pwd)"
    echo "nProcs : ${OFWB_MOCK_NPROCS:-1}"
    echo
}

mock_control_value() {
    local key="$1" fallback="$2"
    local value
    value="$(sed -n "s/^[[:space:]]*${key}[[:space:]]\\+\\([0-9.eE+-]\\+\\)[[:space:]]*;.*/\\1/p" system/controlDict 2>/dev/null | head -n 1)"
    if [ -z "${value}" ]; then
        echo "${fallback}"
    else
        echo "${value}"
    fi
}

mock_delay() {
    echo "${OFWB_MOCK_DELAY:-0.08}"
}

mock_install_trap() {
    trap 'echo; echo "--> SIGTERM received: stopping mock command"; exit 130' TERM INT
}
