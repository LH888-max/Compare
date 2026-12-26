/*
* QHexEdit is a Hex Editor Widget for the Qt Framework
* Copyright (C) 2010-2025 Winfried Simon
*
* This library is free software; you can redistribute it and/or
* modify it under the terms of the GNU Lesser General Public
* License as published by the Free Software Foundation; either
* version 2.1 of the License, or (at your option) any later version.
*
* This library is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
* Lesser General Public License for more details.
*
* You should have received a copy of the GNU Lesser General Public
* License along with this library; if not, see
* https://www.gnu.org/licenses/
*/
// Modified 2026-08-07 for Compare: add grouped, same-length
// multi-byte overwrite commands for bounded binary replacement.
#include "commands.h"
#include <QUndoCommand>


// Helper class to store single byte commands
class CharCommand : public QUndoCommand
{
public:
    enum CCmd {insert, removeAt, overwrite};

    CharCommand(Chunks * chunks, CCmd cmd, qint64 charPos, char newChar,
                       QUndoCommand *parent=nullptr);

    void undo();
    void redo();
    bool mergeWith(const QUndoCommand *command);
    int id() const { return 1234; }

private:
    Chunks * _chunks;
    qint64 _charPos;
    bool _wasChanged;
    char _newChar;
    char _oldChar;
    CCmd _cmd;
};

CharCommand::CharCommand(Chunks * chunks, CCmd cmd, qint64 charPos, char newChar, QUndoCommand *parent)
    : QUndoCommand(parent)
    , _chunks(chunks)
    , _charPos(charPos)
    , _wasChanged(false)
    , _newChar(newChar)
    , _oldChar('\0')
    , _cmd(cmd)
{
}

bool CharCommand::mergeWith(const QUndoCommand *command)
{
    const CharCommand *nextCommand = static_cast<const CharCommand *>(command);
    bool result = false;

    if (_cmd != CharCommand::removeAt)
    {
        if (nextCommand->_cmd == overwrite)
            if (nextCommand->_charPos == _charPos)
            {
                _newChar = nextCommand->_newChar;
                result = true;
            }
    }
    return result;
}

void CharCommand::undo()
{
    switch (_cmd)
    {
        case insert:
            _chunks->removeAt(_charPos);
            break;
        case overwrite:
            _chunks->overwrite(_charPos, _oldChar);
            _chunks->setDataChanged(_charPos, _wasChanged);
            break;
        case removeAt:
            _chunks->insert(_charPos, _oldChar);
            _chunks->setDataChanged(_charPos, _wasChanged);
            break;
    }
}

void CharCommand::redo()
{
    switch (_cmd)
    {
        case insert:
            _chunks->insert(_charPos, _newChar);
            break;
        case overwrite:
        {
            const QByteArray cur = _chunks->data(_charPos, 1);
            if (cur.isEmpty()) break;
            _oldChar = cur.at(0);
            _wasChanged = _chunks->dataChanged(_charPos);
            _chunks->overwrite(_charPos, _newChar);
            break;
        }
        case removeAt:
        {
            const QByteArray cur = _chunks->data(_charPos, 1);
            if (cur.isEmpty()) break;
            _oldChar = cur.at(0);
            _wasChanged = _chunks->dataChanged(_charPos);
            _chunks->removeAt(_charPos);
            break;
        }
    }
}

// Block-level undo command: 1 heap object covers arbitrarily large inserts/removals/overwrites.
class BlockCommand final : public QUndoCommand
{
public:
    enum Kind { Insert, Remove, Overwrite, Replace };

    BlockCommand(Chunks *chunks, Kind kind, qint64 pos, qint64 removeLen,
                 const QByteArray &newBytes, const QString &label, QUndoCommand *parent = nullptr)
        : QUndoCommand(label, parent)
        , _chunks(chunks)
        , _kind(kind)
        , _pos(pos)
        , _removeLen(removeLen)
        , _newBytes(newBytes)
    {
    }

    void undo() override
    {
        if (!_applied)
            return;
        switch (_kind)
        {
        case Insert:
            _chunks->removeRange(_pos, _newBytes.size());
            break;
        case Remove:
            _chunks->insertRange(_pos, _oldBytes, &_oldChanged);
            break;
        case Overwrite:
            _chunks->restoreRange(_pos, _oldBytes, _oldChanged);
            break;
        case Replace:
            _chunks->removeRange(_pos, _newBytes.size());
            _chunks->insertRange(_pos, _oldBytes, &_oldChanged);
            break;
        }
        _applied = false;
    }

    void redo() override
    {
        switch (_kind)
        {
        case Insert:
            _applied = _chunks->insertRange(_pos, _newBytes);
            break;
        case Remove:
            _applied = _chunks->removeRange(_pos, _removeLen, &_oldBytes, &_oldChanged);
            break;
        case Overwrite:
            _applied = _chunks->overwriteRange(_pos, _newBytes, &_oldBytes, &_oldChanged);
            break;
        case Replace:
            _applied = _chunks->removeRange(_pos, _removeLen, &_oldBytes, &_oldChanged)
                && _chunks->insertRange(_pos, _newBytes);
            break;
        }
    }

private:
    Chunks *_chunks;
    Kind _kind;
    qint64 _pos;
    qint64 _removeLen;
    QByteArray _newBytes;
    QByteArray _oldBytes;
    QByteArray _oldChanged;
    bool _applied = false;
};

UndoStack::UndoStack(Chunks * chunks, QObject * parent)
    : QUndoStack(parent)
{
    _chunks = chunks;
    this->setUndoLimit(1000);
}

void UndoStack::insert(qint64 pos, char c)
{
    if ((pos >= 0) && (pos <= _chunks->size()))
    {
        QUndoCommand *cc = new CharCommand(_chunks, CharCommand::insert, pos, c);
        this->push(cc);
    }
}

void UndoStack::insert(qint64 pos, const QByteArray &ba)
{
    if (!ba.isEmpty() && (pos >= 0) && (pos <= _chunks->size()))
    {
        const QString txt = QString::fromUtf8("插入 %1 字节").arg(ba.size());
        this->push(new BlockCommand(_chunks, BlockCommand::Insert, pos, 0, ba, txt));
    }
}

void UndoStack::removeAt(qint64 pos, qint64 len)
{
    if ((pos >= 0) && (pos < _chunks->size()) && len > 0)
    {
        if (len == 1)
        {
            QUndoCommand *cc = new CharCommand(_chunks, CharCommand::removeAt, pos, char(0));
            this->push(cc);
        }
        else
        {
            const qint64 clamped = qMin(len, _chunks->size() - pos);
            const QString txt = QString::fromUtf8("删除 %1 字节").arg(clamped);
            this->push(new BlockCommand(_chunks, BlockCommand::Remove, pos, clamped, QByteArray(), txt));
        }
    }
}

void UndoStack::overwrite(qint64 pos, char c)
{
    if ((pos >= 0) && (pos < _chunks->size()))
    {
        QUndoCommand *cc = new CharCommand(_chunks, CharCommand::overwrite, pos, c);
        this->push(cc);
    }
}

void UndoStack::overwrite(qint64 pos, const QByteArray &ba)
{
    if (ba.isEmpty() || pos < 0 || pos > _chunks->size() - ba.size())
        return;
    const QString txt = QString::fromUtf8("覆写 %1 字节").arg(ba.size());
    this->push(new BlockCommand(_chunks, BlockCommand::Overwrite, pos, ba.size(), ba, txt));
}

void UndoStack::overwrite(qint64 pos, int len, const QByteArray &ba)
{
    if ((pos >= 0) && (pos < _chunks->size()) && len >= 0)
    {
        const QString txt = QString::fromUtf8("覆写 %1 字节").arg(len);
        if (len == ba.size() && pos <= _chunks->size() - len)
        {
            this->push(new BlockCommand(_chunks, BlockCommand::Overwrite, pos, len, ba, txt));
        }
        else
        {
            const qint64 clamped = qMin<qint64>(len, _chunks->size() - pos);
            this->push(new BlockCommand(_chunks, BlockCommand::Replace, pos, clamped, ba, txt));
        }
    }
}
