#!/bin/bash

# Copyright (c) 2026 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
#
# SPDX-License-Identifier: GPL-2.0-only

# Build (or skip, or reuse) one CI image and the images derived from it.
#
# Usage: build-ci-image.sh <image-name> [derived-image-name...]
#
# Environment:
#   NR_CI_UPSTREAM_PROJECT    upstream project path, e.g. cttc-lena/nr
#   NR_CI_UPSTREAM_REGISTRY_IMAGE
#                             upstream registry path holding the "latest" images
#   NR_CI_REGISTRY_IMAGE      registry path this pipeline uses: the upstream one,
#                             or the fork's own when a fork changes the images
#   NR_CI_IMAGE_TAG           "latest", or the branch slug when the branch
#                             changes tools/ci-images/
#   NR_CI_IMAGE_MAX_AGE_DAYS  length of the rebuild period of "latest"
#   CMAKE_VERSION             passed to the Dockerfiles as a build argument
#   FORCE_IMAGE_REBUILD       "true" to always rebuild
#   CI_REGISTRY, CI_REGISTRY_USER, CI_REGISTRY_PASSWORD
#
# Only buildah is needed (no skopeo, no package installs): the state lives in
# tag names, and "buildah manifest inspect" checks whether a tag exists in the
# registry without downloading the image. That command only accepts manifest
# lists, so every image is pushed as a single-entry manifest list. HASH covers the Dockerfiles and the
# build arguments; PERIOD numbers the rebuild periods since the epoch.
#   - ci-<name>:<HASH>-p<PERIOD> (upstream) means "latest" was built from these
#     Dockerfiles during this period; only upstream default branch pipelines
#     build it, so "latest" is rebuilt once per period or when HASH changes;
#   - ci-<name>:<HASH> (upstream) is the "latest" built from these Dockerfiles;
#   - ci-<name>:<branch>-<HASH> means the branch images are up to date. A
#     branch that does not change an image re-tags the upstream ci-<name>:<HASH>
#     instead of rebuilding it.

set -euo pipefail

BASE_NAME=$1
shift
DERIVED_NAMES=("$@")
ALL_NAMES=("$BASE_NAME" "${DERIVED_NAMES[@]}")
CONTEXT=$(dirname "$(readlink -f "$0")")
TAG=${NR_CI_IMAGE_TAG:-latest}

HASH=$(
    {
        echo "CMAKE_VERSION=$CMAKE_VERSION"
        for name in "${ALL_NAMES[@]}"; do
            cat "$CONTEXT/Dockerfile.$name"
        done
    } | sha256sum | cut -c1-16
)
PERIOD=p$(($(date +%s) / 86400 / NR_CI_IMAGE_MAX_AGE_DAYS))
echo "Dockerfile hash for ${ALL_NAMES[*]}: $HASH, period $PERIOD"

# Also needed to look up tags in private fork registries
echo "$CI_REGISTRY_PASSWORD" | buildah login -u "$CI_REGISTRY_USER" --password-stdin "$CI_REGISTRY"

upstream_ref() {
    echo "$NR_CI_UPSTREAM_REGISTRY_IMAGE/ci-$1:$2"
}

branch_ref() {
    echo "$NR_CI_REGISTRY_IMAGE/ci-$1:$2"
}

# Whether every image has tag $2 in the registry path given by function $1
all_exist() {
    local ref_fn=$1 tag=$2 name
    for name in "${ALL_NAMES[@]}"; do
        if ! buildah manifest inspect "$($ref_fn "$name" "$tag")" >/dev/null 2>&1; then
            return 1
        fi
    done
}

ON_DEFAULT_BRANCH=false
if [ "${CI_PROJECT_PATH:-}" == "$NR_CI_UPSTREAM_PROJECT" ] &&
    [ "${CI_PIPELINE_SOURCE:-}" != "merge_request_event" ] &&
    [ "${CI_COMMIT_BRANCH:-}" == "${CI_DEFAULT_BRANCH:-}" ]; then
    ON_DEFAULT_BRANCH=true
fi

FORCE=${FORCE_IMAGE_REBUILD:-false}

if [ "$TAG" == "latest" ]; then
    # Only the upstream default branch may replace "latest": a branch that is
    # behind it would otherwise overwrite "latest" with outdated Dockerfiles.
    if [ "$ON_DEFAULT_BRANCH" != "true" ]; then
        if all_exist upstream_ref "$HASH"; then
            echo "latest matches this branch's Dockerfiles, nothing to do"
        else
            echo "latest is missing or does not match this branch's Dockerfiles;" \
                "only an upstream default branch pipeline rebuilds it"
        fi
        exit 0
    fi
    if [ "$FORCE" != "true" ] && all_exist upstream_ref "$HASH-$PERIOD"; then
        echo "latest was built from these Dockerfiles in this period, nothing to do"
        exit 0
    fi
    PUSH_TAGS=(latest "$HASH" "$HASH-$PERIOD")
    REF_FN=upstream_ref
else
    if [ "$FORCE" != "true" ] && all_exist branch_ref "$TAG-$HASH"; then
        echo "Branch images are up to date, nothing to do"
        exit 0
    fi
    PUSH_TAGS=("$TAG" "$TAG-$HASH")
    REF_FN=branch_ref
fi

# Push local image $1 as a manifest list to every tag in PUSH_TAGS of image $2
push_all() {
    local local_ref=$1 name=$2 list=localhost/ci-$2:list tag
    buildah manifest rm "$list" >/dev/null 2>&1 || true
    buildah manifest create "$list" >/dev/null
    buildah manifest add "$list" "containers-storage:$local_ref" >/dev/null
    for tag in "${PUSH_TAGS[@]}"; do
        buildah manifest push --all "$list" "docker://$($REF_FN "$name" "$tag")"
    done
}

if [ "$TAG" != "latest" ] && [ "$FORCE" != "true" ] && all_exist upstream_ref "$HASH"; then
    echo "Branch does not change these images; re-tagging the upstream ones"
    for name in "${ALL_NAMES[@]}"; do
        buildah pull --quiet "$(upstream_ref "$name" "$HASH")" >/dev/null
        push_all "$(upstream_ref "$name" "$HASH")" "$name"
    done
    exit 0
fi

LOCAL_BASE=localhost/ci-$BASE_NAME:build
buildah build --pull --build-arg "CMAKE_VERSION=$CMAKE_VERSION" \
    -f "$CONTEXT/Dockerfile.$BASE_NAME" -t "$LOCAL_BASE" "$CONTEXT"
push_all "$LOCAL_BASE" "$BASE_NAME"

# Derived images build on the base image just built in local storage
for name in "${DERIVED_NAMES[@]}"; do
    buildah build --pull=never --build-arg "BASE_IMAGE=$LOCAL_BASE" \
        -f "$CONTEXT/Dockerfile.$name" -t "localhost/ci-$name:build" "$CONTEXT"
    push_all "localhost/ci-$name:build" "$name"
done
