---
id: chat
title: Analyze with the AI chat
description: Connect a model and resume local evidence conversations.
section: Guide
parent: overview
order: 20
previous: case
next: mcp
revision: 4
---

## Connect a model {#connect}

Open an evidence file and select **AI Chat** at the bottom of the sidebar. Select a provider, check the endpoint, enter a model and supply an API key if required, then choose **Connect**. With a local Ollama instance, leaving the model blank allows the chat to select an installed model. Choose a model that supports tool calls.

Ask a question such as “What are the first two bytes of `e1`, and which format do they suggest?” CyToolsCore runs read-only analysis against the open sources. `e1` is the primary evidence and `e2` is the comparison when one is open. The selected provider receives the conversation and analysis results used in its reply. The API key and connection URL stay in memory for the application session.

## Resume an analysis {#resume}

A portable copy keeps its conversation history in `UserData/data/chat` inside its own folder. Keep `UserData/` with the application when moving or updating that copy. The profile paths below apply to installed copies.

Messages and tool results are saved locally during the conversation. On Windows, the history lives under `%LOCALAPPDATA%/CyLabs/CyBinaryLab/chat`. On other systems, it lives in the application's preferences directory under `chat`.

Reopen the evidence, select **AI Chat**, choose the saved conversation and select **Resume conversation**. Check the endpoint and re-enter the API key if required. The chat uses the provider and model from the saved conversation. The history key includes normalized paths and SHA-256 digests of both open files. Changing the comparison or modifying the evidence starts a distinct history.

Wait for the history lookup to finish before choosing a conversation. **New conversation** starts a separate exchange. If connection or history lookup fails, follow [chat troubleshooting](doc:troubleshooting#chat). Check the bytes and offsets returned by tools before including a model's interpretation in a report.
